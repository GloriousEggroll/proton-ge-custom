/*
 * VK_LAYER_GE_ams2_queue
 *
 * Native OpenVR and Wine can reach the same VkQueue through different
 * submission paths. Serialize those calls at the Vulkan loader boundary.
 * Do not wait for GPU completion or block work on other queues.
 */
#define VK_NO_PROTOTYPES
#include <vulkan/vk_layer.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

typedef struct Instance
{
    void *key;
    VkInstance handle;
    PFN_vkGetInstanceProcAddr get;
    PFN_GetPhysicalDeviceProcAddr phys;
    struct Instance *next;
} Instance;

typedef struct Queue
{
    VkQueue handle;
    pthread_mutex_t lock;
    struct Queue *next;
} Queue;

typedef struct Device
{
    void *key;
    PFN_vkGetDeviceProcAddr get;
    PFN_vkQueueSubmit submit;
    PFN_vkQueueSubmit2 submit2;
    PFN_vkQueueSubmit2KHR submitKHR;
    PFN_vkQueuePresentKHR present;
    PFN_vkQueueWaitIdle idle;
    PFN_vkQueueBindSparse sparse;
    PFN_vkDestroyDevice destroy;
    Queue *queues;
    struct Device *next;
} Device;

static Instance *instances;
static Device *devices;
static pthread_mutex_t registry = PTHREAD_MUTEX_INITIALIZER;

static void *dispatch_key( const void *handle )
{
    void *dispatch;
    memcpy( &dispatch, handle, sizeof dispatch );
    return dispatch;
}

static Instance *find_instance( const void *handle )
{
    if ( !handle )
        return NULL;
    void *k = dispatch_key( handle );
    pthread_mutex_lock( &registry );
    Instance *i = instances;
    while ( i && i->key != k )
        i = i->next;
    pthread_mutex_unlock( &registry );
    return i;
}

static Device *find_device( const void *handle )
{
    if ( !handle )
        return NULL;
    void *k = dispatch_key( handle );
    pthread_mutex_lock( &registry );
    Device *d = devices;
    while ( d && d->key != k )
        d = d->next;
    pthread_mutex_unlock( &registry );
    return d;
}

// Never hold the registry lock across a driver call. Each VkQueue has its
// own lock so the transfer and graphics queues can signal one another.
static Queue *enter( Device *dev, VkQueue handle )
{
    pthread_mutex_lock( &registry );
    Queue *q = dev->queues;
    while ( q && q->handle != handle )
        q = q->next;
    if ( !q )
    {
        q = calloc( 1, sizeof *q );
        if ( q && pthread_mutex_init( &q->lock, NULL ) )
        {
            free( q );
            q = NULL;
        }
        if ( q )
        {
            q->handle = handle;
            q->next = dev->queues;
            dev->queues = q;
        }
    }
    pthread_mutex_unlock( &registry );
    if ( q )
        pthread_mutex_lock( &q->lock );
    return q;
}

#define ENTER( member )                                                                                      \
    Device *d = find_device( queue );                                                                        \
    if ( !d || !d->member )                                                                                  \
        return VK_ERROR_EXTENSION_NOT_PRESENT;                                                               \
    Queue *q = enter( d, queue );                                                                            \
    if ( !q )                                                                                                \
        return VK_ERROR_OUT_OF_HOST_MEMORY

static VkResult leave( Queue *q, VkResult result )
{
    pthread_mutex_unlock( &q->lock );
    return result;
}

static VkResult VKAPI_CALL submit( VkQueue queue, uint32_t n, const VkSubmitInfo *s, VkFence f )
{
    ENTER( submit );
    return leave( q, d->submit( queue, n, s, f ) );
}

static VkResult VKAPI_CALL submit2( VkQueue queue, uint32_t n, const VkSubmitInfo2 *s, VkFence f )
{
    ENTER( submit2 );
    return leave( q, d->submit2( queue, n, s, f ) );
}

static VkResult VKAPI_CALL submitKHR( VkQueue queue, uint32_t n, const VkSubmitInfo2 *s, VkFence f )
{
    ENTER( submitKHR );
    return leave( q, d->submitKHR( queue, n, s, f ) );
}

static VkResult VKAPI_CALL present( VkQueue queue, const VkPresentInfoKHR *p )
{
    ENTER( present );
    return leave( q, d->present( queue, p ) );
}

static VkResult VKAPI_CALL sparse( VkQueue queue, uint32_t n, const VkBindSparseInfo *s, VkFence f )
{
    ENTER( sparse );
    return leave( q, d->sparse( queue, n, s, f ) );
}

static VkResult VKAPI_CALL idle( VkQueue queue )
{
    ENTER( idle );
    return leave( q, d->idle( queue ) );
}
#undef ENTER

static VkResult VKAPI_CALL create_instance( const VkInstanceCreateInfo *info,
                                            const VkAllocationCallbacks *alloc, VkInstance *out )
{
    VkLayerInstanceCreateInfo *l = (void *)info->pNext;
    while ( l && ( l->sType != VK_STRUCTURE_TYPE_LOADER_INSTANCE_CREATE_INFO ||
                   l->function != VK_LAYER_LINK_INFO ) )
        l = (void *)l->pNext;
    if ( !l || !l->u.pLayerInfo )
        return VK_ERROR_INITIALIZATION_FAILED;
    Instance *i = calloc( 1, sizeof *i );
    if ( !i )
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    i->get = l->u.pLayerInfo->pfnNextGetInstanceProcAddr;
    i->phys = l->u.pLayerInfo->pfnNextGetPhysicalDeviceProcAddr;
    l->u.pLayerInfo = l->u.pLayerInfo->pNext;
    PFN_vkCreateInstance fn = (PFN_vkCreateInstance)i->get( NULL, "vkCreateInstance" );
    VkResult r = fn ? fn( info, alloc, out ) : VK_ERROR_INITIALIZATION_FAILED;
    if ( r != VK_SUCCESS )
    {
        free( i );
        return r;
    }
    i->key = dispatch_key( *out );
    i->handle = *out;
    pthread_mutex_lock( &registry );
    i->next = instances;
    instances = i;
    pthread_mutex_unlock( &registry );
    return r;
}

static void VKAPI_CALL destroy_instance( VkInstance handle, const VkAllocationCallbacks *alloc )
{
    Instance *i = find_instance( handle );
    if ( !i )
        return;
    PFN_vkDestroyInstance fn = (PFN_vkDestroyInstance)i->get( handle, "vkDestroyInstance" );
    pthread_mutex_lock( &registry );
    Instance **p = &instances;
    while ( *p != i )
        p = &( *p )->next;
    *p = i->next;
    pthread_mutex_unlock( &registry );
    fn( handle, alloc );
    free( i );
}

static VkResult VKAPI_CALL create_device( VkPhysicalDevice gpu, const VkDeviceCreateInfo *info,
                                          const VkAllocationCallbacks *alloc, VkDevice *out )
{
    Instance *i = find_instance( gpu );
    VkLayerDeviceCreateInfo *l = (void *)info->pNext;
    while ( l &&
            ( l->sType != VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO || l->function != VK_LAYER_LINK_INFO ) )
        l = (void *)l->pNext;
    if ( !i || !l || !l->u.pLayerInfo )
        return VK_ERROR_INITIALIZATION_FAILED;
    Device *d = calloc( 1, sizeof *d );
    if ( !d )
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    d->get = l->u.pLayerInfo->pfnNextGetDeviceProcAddr;
    PFN_vkCreateDevice fn =
        (PFN_vkCreateDevice)l->u.pLayerInfo->pfnNextGetInstanceProcAddr( i->handle, "vkCreateDevice" );
    l->u.pLayerInfo = l->u.pLayerInfo->pNext;
    VkResult r = fn ? fn( gpu, info, alloc, out ) : VK_ERROR_INITIALIZATION_FAILED;
    if ( r != VK_SUCCESS )
    {
        free( d );
        return r;
    }
    d->key = dispatch_key( *out );
#define LOAD( field, cmd ) d->field = (PFN_##cmd)d->get( *out, #cmd )
    LOAD( submit, vkQueueSubmit );
    LOAD( submit2, vkQueueSubmit2 );
    LOAD( submitKHR, vkQueueSubmit2KHR );
    LOAD( present, vkQueuePresentKHR );
    LOAD( idle, vkQueueWaitIdle );
    LOAD( sparse, vkQueueBindSparse );
    LOAD( destroy, vkDestroyDevice );
#undef LOAD
    pthread_mutex_lock( &registry );
    d->next = devices;
    devices = d;
    pthread_mutex_unlock( &registry );
    return r;
}

static void VKAPI_CALL destroy_device( VkDevice handle, const VkAllocationCallbacks *alloc )
{
    Device *d = find_device( handle );
    if ( !d )
        return;
    pthread_mutex_lock( &registry );
    Device **p = &devices;
    while ( *p != d )
        p = &( *p )->next;
    *p = d->next;
    pthread_mutex_unlock( &registry );
    d->destroy( handle, alloc );
    while ( d->queues )
    {
        Queue *q = d->queues;
        d->queues = q->next;
        pthread_mutex_destroy( &q->lock );
        free( q );
    }
    free( d );
}

#define MATCH( cmd, fn )                                                                                     \
    if ( !strcmp( name, #cmd ) )                                                                             \
        return (PFN_vkVoidFunction)fn

static PFN_vkVoidFunction VKAPI_CALL gdpa( VkDevice dev, const char *name );

static PFN_vkVoidFunction wrap( const char *name, PFN_vkVoidFunction next )
{
    if ( !next )
        return NULL;
    MATCH( vkGetDeviceProcAddr, gdpa );
    MATCH( vkDestroyDevice, destroy_device );
    MATCH( vkQueueSubmit, submit );
    MATCH( vkQueueSubmit2, submit2 );
    MATCH( vkQueueSubmit2KHR, submitKHR );
    MATCH( vkQueueWaitIdle, idle );
    MATCH( vkQueueBindSparse, sparse );
    MATCH( vkQueuePresentKHR, present );
    return next;
}

static PFN_vkVoidFunction VKAPI_CALL gdpa( VkDevice dev, const char *name )
{
    Device *d = find_device( dev );
    return d ? wrap( name, d->get( dev, name ) ) : NULL;
}

static PFN_vkVoidFunction VKAPI_CALL gipa( VkInstance handle, const char *name )
{
    MATCH( vkGetInstanceProcAddr, gipa );
    MATCH( vkCreateInstance, create_instance );
    MATCH( vkGetDeviceProcAddr, gdpa );
    MATCH( vkCreateDevice, create_device );
    MATCH( vkDestroyInstance, destroy_instance );
    Instance *i = find_instance( handle );
    return i ? wrap( name, i->get( handle, name ) ) : NULL;
}

static PFN_vkVoidFunction VKAPI_CALL phys( VkInstance handle, const char *name )
{
    Instance *i = find_instance( handle );
    return i && i->phys ? i->phys( handle, name ) : NULL;
}

__attribute__((visibility("default")))
VkResult VKAPI_CALL vkNegotiateLoaderLayerInterfaceVersion( VkNegotiateLayerInterface *p )
{
    if ( !p || p->loaderLayerInterfaceVersion < 2 )
        return VK_ERROR_INITIALIZATION_FAILED;
    p->loaderLayerInterfaceVersion = 2;
    p->pfnGetInstanceProcAddr = gipa;
    p->pfnGetDeviceProcAddr = gdpa;
    p->pfnGetPhysicalDeviceProcAddr = phys;
    return VK_SUCCESS;
}
