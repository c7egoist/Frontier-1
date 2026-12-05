/*============================================================================================================================================
                                                              PLANTOPTICS.JS
============================================================================================================================================*/
// Local PBR illumination, contact shading, atmospheric depth and a linear-colour display transform.

import * as THREE from '../ParticleEditor/Vendor/three.esm.min.js';

export function ConstructIllumination(Scene, Renderer)
{
    Scene.background = new THREE.Color('#263a43');
    Scene.fog = new THREE.FogExp2('#293d46', 0.007);
    const Hemisphere = new THREE.HemisphereLight('#c2dfeb', '#6f7361', 1.6);
    Scene.add(Hemisphere);
    const Key = new THREE.DirectionalLight('#d4ebef', 2.8);
    Key.position.set(-22, 46, 35);
    Key.target.position.set(0, 4, -20);
    Key.castShadow = true;
    Key.shadow.mapSize.set(2048, 2048);
    Key.shadow.camera.left = -82;
    Key.shadow.camera.right = 82;
    Key.shadow.camera.top = 74;
    Key.shadow.camera.bottom = -74;
    Key.shadow.camera.near = 1;
    Key.shadow.camera.far = 170;
    Key.shadow.bias = -0.00035;
    Key.shadow.normalBias = 0.08;
    Key.shadow.radius = 2;
    Scene.add(Key, Key.target);
    const Fill = new THREE.DirectionalLight('#d9b889', 0.65);
    Fill.position.set(50, 22, 30);
    Scene.add(Fill);
    const Rim = new THREE.DirectionalLight('#badce8', 2.0);
    Rim.position.set(-15, 28, -65);
    Scene.add(Rim);
    const Practicals = [];
    for (const X of [-32, 1, 34])
    {
        const Light = new THREE.SpotLight('#c8e9ec', 4300, 95, 0.55, 0.65, 2);
        Light.position.set(X - 4, 37, -7);
        Light.target.position.set(X, 0, -26);
        Scene.add(Light, Light.target);
        Practicals.push(Light);
    }
    const Accent = new THREE.PointLight('#ffc577', 170, 23, 2);
    Accent.position.set(0, 1.6, -14);
    Scene.add(Accent);
    const Environment = new THREE.Scene();
    Environment.background = new THREE.Color('#83999f');
    const Walls = new THREE.Mesh(new THREE.BoxGeometry(130, 75, 140), new THREE.MeshBasicMaterial({ color: '#35484c', side: THREE.BackSide }));
    Environment.add(Walls);
    const White = new THREE.MeshBasicMaterial({ color: new THREE.Color(4, 5, 5.3) });
    const Warm = new THREE.MeshBasicMaterial({ color: new THREE.Color(2.7, 2.3, 1.7) });
    for (const X of [-38, -16, 16, 38])
    {
        const Panel = new THREE.Mesh(new THREE.BoxGeometry(11, 0.5, 90), White);
        Panel.position.set(X, 34, 0);
        Environment.add(Panel);
    }
    for (const X of [-63, 63])
    {
        const Panel = new THREE.Mesh(new THREE.BoxGeometry(0.5, 8, 110), Warm);
        Panel.position.set(X, -3, 0);
        Environment.add(Panel);
    }
    const Prefilter = new THREE.PMREMGenerator(Renderer);
    const RadianceTexture = Prefilter.fromScene(Environment, 0.06, 0.1, 300);
    Scene.environment = RadianceTexture.texture;
    Scene.environmentIntensity = 0.85;
    Prefilter.dispose();
    Environment.traverse(Part =>
    {
        if (Part.geometry) Part.geometry.dispose();
    });
    Walls.material.dispose();
    White.dispose();
    Warm.dispose();
    return { Hemisphere, Key, Fill, Rim, Practicals, RadianceTexture, Accent };
}

export function ConstructAtmosphere(Scene)
{
    const Sheet = document.createElement('canvas');
    Sheet.width = Sheet.height = 32;
    const Pen = Sheet.getContext('2d');
    const Gradient = Pen.createRadialGradient(16, 16, 0, 16, 16, 16);
    Gradient.addColorStop(0, '#d8e9dc');
    Gradient.addColorStop(0.18, '#d8e9dcaa');
    Gradient.addColorStop(1, '#d8e9dc00');
    Pen.fillStyle = Gradient;
    Pen.fillRect(0, 0, 32, 32);
    const Positions = new Float32Array(900 * 3);
    for (let Index = 0; Index < Positions.length; Index += 3)
    {
        Positions[Index] = Math.sin(Index * 58.13) * 59;
        Positions[Index + 1] = ((Index * 0.0127) % 1) * 37 + 1;
        Positions[Index + 2] = Math.cos(Index * 18.92) * 71;
    }
    const Geometry = new THREE.BufferGeometry();
    Geometry.setAttribute('position', new THREE.BufferAttribute(Positions, 3));
    const Material = new THREE.PointsMaterial({ color: '#d5dcc3', size: 0.095, map: new THREE.CanvasTexture(Sheet), transparent: true, opacity: 0.23, depthWrite: false, blending: THREE.AdditiveBlending });
    const Dust = new THREE.Points(Geometry, Material);
    Scene.add(Dust);
    return Dust;
}

export function ConstructPlantOptics(Renderer, Scene, Camera)
{
    const Dimensions = new THREE.Vector2();
    Renderer.getDrawingBufferSize(Dimensions);
    const ColourTarget = new THREE.WebGLRenderTarget(Dimensions.x, Dimensions.y, {
        type: THREE.HalfFloatType, format: THREE.RGBAFormat,
        minFilter: THREE.LinearFilter, magFilter: THREE.LinearFilter,
        depthBuffer: true, stencilBuffer: false, samples: Math.min(4, Renderer.capabilities.maxSamples)
    });
    ColourTarget.depthTexture = new THREE.DepthTexture(Dimensions.x, Dimensions.y, THREE.UnsignedIntType);
    const DisplayScene = new THREE.Scene();
    const DisplayCamera = new THREE.OrthographicCamera(-1, 1, 1, -1, 0, 1);
    const DisplayMaterial = new THREE.ShaderMaterial({
        uniforms: {
            ColourTexture: { value: ColourTarget.texture },
            DepthTexture: { value: ColourTarget.depthTexture },
            PixelSize: { value: new THREE.Vector2(1 / Dimensions.x, 1 / Dimensions.y) },
            ProjectionInverse: { value: Camera.projectionMatrixInverse },
            ProjectionScale: { value: Camera.projectionMatrix.elements[5] },
            Exposure: { value: 1.13 },
            DetailEnabled: { value: 1 }
        },
        vertexShader: `
            varying vec2 ScreenUv;
            void main()
            {
                ScreenUv = uv;
                gl_Position = vec4(position.xy, 0.0, 1.0);
            }`,
        fragmentShader: `
            precision highp float;
            uniform sampler2D ColourTexture;
            uniform sampler2D DepthTexture;
            uniform vec2 PixelSize;
            uniform mat4 ProjectionInverse;
            uniform float ProjectionScale;
            uniform float Exposure;
            uniform float DetailEnabled;
            varying vec2 ScreenUv;

            vec3 RetrievePosition(vec2 Uv)
            {
                float Depth = texture2D(DepthTexture, Uv).r;
                vec4 Homogeneous = ProjectionInverse * vec4(Uv * 2.0 - 1.0, Depth * 2.0 - 1.0, 1.0);
                return Homogeneous.xyz / Homogeneous.w;
            }
            vec3 Film(vec3 Radiance)
            {
                return clamp((Radiance * (2.51 * Radiance + 0.03)) / (Radiance * (2.43 * Radiance + 0.59) + 0.14), 0.0, 1.0);
            }
            void main()
            {
                vec3 Colour = texture2D(ColourTexture, ScreenUv).rgb;
                float Depth = texture2D(DepthTexture, ScreenUv).r;
                float Occlusion = 0.0;
                if (Depth < 0.99998 && DetailEnabled > 0.5)
                {
                    vec3 Position = RetrievePosition(ScreenUv);
                    vec3 Normal = normalize(cross(dFdx(Position), dFdy(Position)));
                    if (dot(Normal, -Position) < 0.0) Normal = -Normal;
                    float Radius = clamp(1.25 * ProjectionScale / max(-Position.z, 1.0), 0.002, 0.09);
                    float Aspect = PixelSize.y / PixelSize.x;
                    for (int Index = 0; Index < 10; ++Index)
                    {
                        float Angle = float(Index) * 2.399963;
                        float StepRadius = Radius * (0.35 + float(Index) * 0.065);
                        vec2 Offset = vec2(cos(Angle) / Aspect, sin(Angle)) * StepRadius;
                        vec3 Neighbour = RetrievePosition(clamp(ScreenUv + Offset, 0.001, 0.999));
                        vec3 Difference = Neighbour - Position;
                        float Distance = length(Difference);
                        float Facing = max(dot(Normal, Difference / max(Distance, 0.0001)) - 0.12, 0.0);
                        Occlusion += Facing * (1.0 - smoothstep(0.05, 2.6, Distance));
                    }
                    Colour *= 1.0 - clamp(Occlusion * 0.115, 0.0, 0.42);
                }
                vec3 Glare = vec3(0.0);
                for (int Index = 0; Index < 8; ++Index)
                {
                    float Angle = float(Index) * 0.785398;
                    vec2 Offset = vec2(cos(Angle), sin(Angle)) * PixelSize * 6.0;
                    vec3 Neighbour = texture2D(ColourTexture, ScreenUv + Offset).rgb;
                    Glare += max(Neighbour - 2.1, vec3(0.0));
                }
                Colour += Glare * 0.018;
                Colour = Film(Colour * Exposure);
                float Luminance = dot(Colour, vec3(0.2126, 0.7152, 0.0722));
                Colour = mix(vec3(Luminance), Colour, 0.89);
                vec2 Centre = ScreenUv * 2.0 - 1.0;
                Colour *= 1.0 - dot(Centre, Centre) * 0.105;
                Colour = pow(max(Colour, vec3(0.0)), vec3(1.0 / 2.2));
                float Grain = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) - 0.5;
                gl_FragColor = vec4(Colour + Grain * 0.004, 1.0);
            }`,
        depthTest: false, depthWrite: false
    });
    DisplayScene.add(new THREE.Mesh(new THREE.PlaneGeometry(2, 2), DisplayMaterial));
    const Reading = { SceneTriangles: 0, SceneCalls: 0 };
    const Graphics = Renderer.getContext();
    let Completion = null;
    function QueryReady()
    {
        if (!Completion) return true;
        const CompletionReading = Graphics.clientWaitSync(Completion, 0, 0);
        if (CompletionReading === Graphics.TIMEOUT_EXPIRED) return false;
        Graphics.deleteSync(Completion);
        Completion = null;
        return true;
    }
    Renderer.info.autoReset = false;
    return {
        Reading,
        QueryReady,
        Target: ColourTarget,
        DisplayMaterial,
        Resize(Width, Height)
        {
            ColourTarget.setSize(Width, Height);
            DisplayMaterial.uniforms.PixelSize.value.set(1 / Width, 1 / Height);
            DisplayMaterial.uniforms.ProjectionScale.value = Camera.projectionMatrix.elements[5];
            DisplayMaterial.uniforms.ProjectionInverse.value = Camera.projectionMatrixInverse;
        },
        Render()
        {
            // Keep at most one full-resolution image in flight on integrated or software graphics devices.
            if (!QueryReady()) return false;
            Renderer.info.reset();
            Renderer.setRenderTarget(ColourTarget);
            Renderer.render(Scene, Camera);
            Reading.SceneTriangles = Renderer.info.render.triangles;
            Reading.SceneCalls = Renderer.info.render.calls;
            Renderer.setRenderTarget(null);
            Renderer.render(DisplayScene, DisplayCamera);
            Completion = Graphics.fenceSync(Graphics.SYNC_GPU_COMMANDS_COMPLETE, 0);
            Graphics.flush();
            return true;
        }
    };
}
