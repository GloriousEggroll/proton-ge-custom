##
## Automobilista 2 OpenVR queue synchronization
##

ifeq ($(TARGET_ARCH),x86_64)
ifeq ($(findstring ams2-queue,$(WITHOUT_VKLAYERS)),)

AMS2_QUEUE_CMAKE_ARGS = \
  -DCMAKE_BUILD_TYPE=release \
  -DVULKAN_HEADERS_INCLUDE_DIR=$(abspath $(SRCDIR))/Vulkan-Headers/include

$(eval $(call rules-source,ams2-queue,$(SRCDIR)/vklayers/ams2-queue))
$(eval $(call rules-cmake,ams2-queue,x86_64,unix))

$(OBJ)/.ams2-queue-x86_64-post-build:
	mkdir -p $(DST_DIR)/share/ams2-queue/implicit_layer.d/
	cp -a $(AMS2_QUEUE_x86_64_DST)/share/vulkan/implicit_layer.d/VkLayer_GE_ams2_queue.json \
		$(DST_DIR)/share/ams2-queue/implicit_layer.d/
	touch $@

all-dist: ams2-queue

endif # WITHOUT_VKLAYERS
endif # TARGET_ARCH=x86_64
