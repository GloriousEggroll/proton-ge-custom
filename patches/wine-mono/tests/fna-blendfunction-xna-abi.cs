using System;
using System.Reflection;
using Microsoft.Xna.Framework;
using Microsoft.Xna.Framework.Graphics;

// Standalone regression test for XNA 4.0 BlendFunction.Min (3) / Max (4) ABI
// compatibility in WineMono.FNA (FNA#893, wine-mono#243).
// Run against both baseline and patched WineMono.FNA. No game assets required.
internal sealed class BlendFunctionXnaAbiTest : Game
{
    private const BlendFunction XnaMin = (BlendFunction) 3;
    private const BlendFunction XnaMax = (BlendFunction) 4;

    private readonly GraphicsDeviceManager manager;

    private BlendFunctionXnaAbiTest()
    {
        manager = new GraphicsDeviceManager(this);
        manager.PreferredBackBufferWidth = 64;
        manager.PreferredBackBufferHeight = 64;
    }

    private static void Check(bool condition, string message)
    {
        if (!condition)
            throw new Exception(message);
    }

    private static void CheckNear(byte actual, byte expected, string label)
    {
        int diff = Math.Abs((int) actual - (int) expected);
        if (diff > 2)
            throw new Exception(string.Format("{0}: expected {1}, got {2}", label, expected, actual));
    }

    private static void CheckEnumAndCacheAbi(GraphicsDevice device)
    {
        // 1. Public XNA 4.0 numeric enum contract: Min = 3, Max = 4 (checked at runtime via reflection).
        Check((int) Enum.Parse(typeof(BlendFunction), "Add") == 0, "BlendFunction.Add must be 0");
        Check((int) Enum.Parse(typeof(BlendFunction), "Subtract") == 1, "BlendFunction.Subtract must be 1");
        Check((int) Enum.Parse(typeof(BlendFunction), "ReverseSubtract") == 2, "BlendFunction.ReverseSubtract must be 2");
        Check((int) Enum.Parse(typeof(BlendFunction), "Min") == 3, "BlendFunction.Min must be 3 (XNA 4.0 ABI)");
        Check((int) Enum.Parse(typeof(BlendFunction), "Max") == 4, "BlendFunction.Max must be 4 (XNA 4.0 ABI)");
        Check(XnaMin.ToString() == "Min", "Raw value 3 must format as Min");
        Check(XnaMax.ToString() == "Max", "Raw value 4 must format as Max");

        // 2. BlendState accessors round-trip XNA values and translate to FNA3D ABI (Max=3, Min=4).
        using (var minState = new BlendState
        {
            ColorBlendFunction = XnaMin,
            AlphaBlendFunction = XnaMin,
            ColorSourceBlend = Blend.One,
            ColorDestinationBlend = Blend.One,
            AlphaSourceBlend = Blend.One,
            AlphaDestinationBlend = Blend.One
        })
        using (var maxState = new BlendState
        {
            ColorBlendFunction = XnaMax,
            AlphaBlendFunction = XnaMax,
            ColorSourceBlend = Blend.One,
            ColorDestinationBlend = Blend.One,
            AlphaSourceBlend = Blend.One,
            AlphaDestinationBlend = Blend.One
        })
        {
            Check(minState.ColorBlendFunction == XnaMin, "ColorBlendFunction getter lost Min (3)");
            Check(minState.AlphaBlendFunction == XnaMin, "AlphaBlendFunction getter lost Min (3)");
            Check(maxState.ColorBlendFunction == XnaMax, "ColorBlendFunction getter lost Max (4)");
            Check(maxState.AlphaBlendFunction == XnaMax, "AlphaBlendFunction getter lost Max (4)");

            FieldInfo stateField = typeof(BlendState).GetField("state",
                BindingFlags.Instance | BindingFlags.NonPublic);
            Check(stateField != null, "BlendState.state field not found");
            object minNative = stateField.GetValue(minState);
            object maxNative = stateField.GetValue(maxState);
            FieldInfo colorFnField = minNative.GetType().GetField("colorBlendFunction");
            FieldInfo alphaFnField = minNative.GetType().GetField("alphaBlendFunction");
            Check(Convert.ToInt32(colorFnField.GetValue(minNative)) == 4,
                "FNA3D_BlendState.colorBlendFunction for XNA Min(3) must be FNA3D_BLENDFUNCTION_MIN(4)");
            Check(Convert.ToInt32(alphaFnField.GetValue(minNative)) == 4,
                "FNA3D_BlendState.alphaBlendFunction for XNA Min(3) must be FNA3D_BLENDFUNCTION_MIN(4)");
            Check(Convert.ToInt32(colorFnField.GetValue(maxNative)) == 3,
                "FNA3D_BlendState.colorBlendFunction for XNA Max(4) must be FNA3D_BLENDFUNCTION_MAX(3)");
            Check(Convert.ToInt32(alphaFnField.GetValue(maxNative)) == 3,
                "FNA3D_BlendState.alphaBlendFunction for XNA Max(4) must be FNA3D_BLENDFUNCTION_MAX(3)");

            // 3. Effect.XNABlendOp table (indexed by MOJOSHADER_blendOp: MIN=4, MAX=5).
            FieldInfo xnaBlendOpField = typeof(Effect).GetField("XNABlendOp",
                BindingFlags.Static | BindingFlags.NonPublic);
            Check(xnaBlendOpField != null, "Effect.XNABlendOp field not found");
            var xnaBlendOp = (BlendFunction[]) xnaBlendOpField.GetValue(null);
            Check(xnaBlendOp[4] == XnaMin, "Effect.XNABlendOp[MOJOSHADER_BLENDOP_MIN] must be Min (3)");
            Check(xnaBlendOp[5] == XnaMax, "Effect.XNABlendOp[MOJOSHADER_BLENDOP_MAX] must be Max (4)");

            // 4. PipelineCache hashing and effect-state merge round-trip.
            FieldInfo pcField = typeof(GraphicsDevice).GetField("PipelineCache",
                BindingFlags.Instance | BindingFlags.NonPublic);
            Check(pcField != null, "GraphicsDevice.PipelineCache field not found");
            object cache = pcField.GetValue(device);
            Type pcType = cache.GetType();
            MethodInfo getHash = pcType.GetMethod("GetBlendHash", new[] { typeof(BlendState) });
            object minHash = getHash.Invoke(null, new object[] { minState });
            object maxHash = getHash.Invoke(null, new object[] { maxState });
            Check(!minHash.Equals(maxHash), "PipelineCache.GetBlendHash collided for Min and Max");

            device.BlendState = minState;
            pcType.GetMethod("BeginApplyBlend").Invoke(cache, null);
            Check((BlendFunction) pcType.GetField("ColorBlendFunction").GetValue(cache) == XnaMin,
                "PipelineCache.BeginApplyBlend lost ColorBlendFunction Min");
            pcType.GetField("AlphaBlendFunction").SetValue(cache, XnaMax);
            pcType.GetMethod("EndApplyBlend").Invoke(cache, null);
            Check(device.BlendState.ColorBlendFunction == XnaMin,
                "PipelineCache.EndApplyBlend lost ColorBlendFunction Min");
            Check(device.BlendState.AlphaBlendFunction == XnaMax,
                "PipelineCache.EndApplyBlend lost AlphaBlendFunction Max");
        }
    }

    private static void DrawFullQuad(GraphicsDevice device, BasicEffect effect, Color color)
    {
        var verts = new[]
        {
            new VertexPositionColor(new Vector3(-1, -1, 0), color),
            new VertexPositionColor(new Vector3(-1,  1, 0), color),
            new VertexPositionColor(new Vector3( 1, -1, 0), color),
            new VertexPositionColor(new Vector3( 1, -1, 0), color),
            new VertexPositionColor(new Vector3(-1,  1, 0), color),
            new VertexPositionColor(new Vector3( 1,  1, 0), color)
        };
        effect.CurrentTechnique.Passes[0].Apply();
        device.DrawUserPrimitives(PrimitiveType.TriangleList, verts, 0, 2);
    }

    protected override void LoadContent()
    {
        GraphicsDevice device = GraphicsDevice;
        CheckEnumAndCacheAbi(device);

        using (var target = new RenderTarget2D(device, 16, 16, false,
            SurfaceFormat.Color, DepthFormat.None, 0, RenderTargetUsage.PreserveContents))
        using (var effect = new BasicEffect(device))
        using (var minBlend = new BlendState
        {
            ColorBlendFunction = XnaMin,
            AlphaBlendFunction = XnaMin,
            ColorSourceBlend = Blend.One,
            ColorDestinationBlend = Blend.One,
            AlphaSourceBlend = Blend.One,
            AlphaDestinationBlend = Blend.One
        })
        using (var maxBlend = new BlendState
        {
            ColorBlendFunction = XnaMax,
            AlphaBlendFunction = XnaMax,
            ColorSourceBlend = Blend.One,
            ColorDestinationBlend = Blend.One,
            AlphaSourceBlend = Blend.One,
            AlphaDestinationBlend = Blend.One
        })
        {
            var pixels = new Color[16 * 16];
            effect.VertexColorEnabled = true;
            device.DepthStencilState = DepthStencilState.None;
            device.RasterizerState = RasterizerState.CullNone;

            // GPU Test 1: Raw XNA Min (3) across RGBA.
            device.SetRenderTarget(target);
            device.Clear(new Color(200, 100, 150, 200));
            device.BlendState = minBlend;
            DrawFullQuad(device, effect, new Color(50, 250, 150, 40));
            device.SetRenderTarget(null);
            target.GetData(pixels);
            Color p1 = pixels[8 * 16 + 8];
            CheckNear(p1.R, 50, "Min.R");
            CheckNear(p1.G, 100, "Min.G");
            CheckNear(p1.B, 150, "Min.B");
            CheckNear(p1.A, 40, "Min.A");

            // GPU Test 2: Raw XNA Max (4) across RGBA.
            device.SetRenderTarget(target);
            device.Clear(new Color(200, 100, 150, 40));
            device.BlendState = maxBlend;
            DrawFullQuad(device, effect, new Color(50, 250, 150, 200));
            device.SetRenderTarget(null);
            target.GetData(pixels);
            Color p2 = pixels[8 * 16 + 8];
            CheckNear(p2.R, 200, "Max.R");
            CheckNear(p2.G, 250, "Max.G");
            CheckNear(p2.B, 150, "Max.B");
            CheckNear(p2.A, 200, "Max.A");

            // GPU Test 3: Multi-channel Min-clear / Max-write / Min-occlude sequence.
            device.SetRenderTarget(target);
            device.Clear(new Color(0, 0, 0, 0));
            device.BlendState = minBlend;
            DrawFullQuad(device, effect, new Color(0, 255, 255, 255));
            device.BlendState = maxBlend;
            DrawFullQuad(device, effect, new Color(200, 0, 0, 0));
            device.BlendState = minBlend;
            DrawFullQuad(device, effect, new Color(255, 0, 255, 255));
            device.BlendState = maxBlend;
            DrawFullQuad(device, effect, new Color(0, 160, 0, 0));
            device.BlendState = minBlend;
            DrawFullQuad(device, effect, new Color(60, 255, 255, 255));
            device.SetRenderTarget(null);
            target.GetData(pixels);
            Color p3 = pixels[8 * 16 + 8];
            CheckNear(p3.R, 60, "Packed.R");
            CheckNear(p3.G, 160, "Packed.G");
            CheckNear(p3.B, 0, "Packed.B");
            CheckNear(p3.A, 0, "Packed.A");
        }

        Console.WriteLine("PASS: BlendFunction XNA 4.0 ABI (Min=3, Max=4), PipelineCache, and rendered RGBA pixels");
        Exit();
    }

    public static int Main()
    {
        try
        {
            using (var game = new BlendFunctionXnaAbiTest())
                game.Run();
            return 0;
        }
        catch (Exception error)
        {
            Console.Error.WriteLine(error);
            return 1;
        }
    }
}
