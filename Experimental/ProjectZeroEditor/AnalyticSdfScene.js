// Browser-only signed-distance preview for the scene's analytic primitives.
// Each rasterized bounding box is only a ray entry volume: the fragment shader
// sphere-traces the actual primitive field and writes the hit's depth.
import { THREE } from "../Shared/Studio/Render.js";

const Kinds = { cube: 0, sphere: 1, cylinder: 2, cone: 3, torus: 4 };
export function AnalyticSdfMaterial(Shape, Geometry, Colour, Selected = false, Debug = "surface") {
  if (!(Shape in Kinds)) return null;
  Geometry.computeBoundingBox();
  const Box = Geometry.boundingBox, Size = Box.getSize(new THREE.Vector3());
  const Half = Size.clone().multiplyScalar(0.5);
  const Uniforms = {
    kind: { value: Kinds[Shape] }, extent: { value: Half }, debugMode: { value: Debug === "normals" ? 1 : Debug === "steps" ? 2 : 0 },
    eyeLocal: { value: new THREE.Vector3() }, tint: { value: new THREE.Color(Colour) }, selected: { value: Selected ? 1 : 0 },
  };
  const Material = new THREE.ShaderMaterial({
    uniforms: Uniforms,
    vertexShader: `varying vec3 vLocal; void main(){ vLocal=position; gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.0); }`,
    fragmentShader: `
      uniform int kind; uniform vec3 extent, eyeLocal, tint; uniform int selected, debugMode; varying vec3 vLocal;
      uniform mat3 normalMatrix; uniform mat4 projectionMatrix, modelViewMatrix;
      float field(vec3 p){
        if(kind==0){ vec3 q=abs(p)-extent; return length(max(q,0.0))+min(max(q.x,max(q.y,q.z)),0.0); }
        if(kind==1) return length(p)-extent.x;
        if(kind==2){ vec2 q=abs(vec2(length(p.xz),p.y))-vec2(extent.x,extent.y); return min(max(q.x,q.y),0.0)+length(max(q,0.0)); }
        if(kind==3){
          vec2 q=vec2(length(p.xz),p.y); float h=extent.y; float r=extent.x;
          vec2 k1=vec2(0.0,h), k2=vec2(-r,2.0*h);
          vec2 ca=vec2(q.x-min(q.x,(q.y<0.0)?r:0.0),abs(q.y)-h);
          vec2 cb=q-k1+k2*clamp(dot(k1-q,k2)/dot(k2,k2),0.0,1.0);
          return ((cb.x<0.0 && ca.y<0.0)?-1.0:1.0)*sqrt(min(dot(ca,ca),dot(cb,cb)));
        }
        float minorRadius=extent.y, majorRadius=extent.x-minorRadius;
        return length(vec2(length(p.xz)-majorRadius,p.y))-minorRadius;
      }
      void main(){
        vec3 ray=normalize(vLocal-eyeLocal); float t=0.0; vec3 p=vLocal; bool hit=false;
        float limit=length(extent)*4.0+0.1; float steps=0.0;
        for(int i=0;i<120;i++){ steps=float(i); float d=field(p); if(abs(d)<0.0008){hit=true;break;} t+=max(abs(d)*0.8,0.0005); if(t>limit) break; p=vLocal+ray*t; }
        if(!hit) discard;
        float e=0.0015; vec3 n=normalize(vec3(field(p+vec3(e,0,0))-field(p-vec3(e,0,0)),field(p+vec3(0,e,0))-field(p-vec3(0,e,0)),field(p+vec3(0,0,e))-field(p-vec3(0,0,e))));
        vec3 normal=normalize(normalMatrix*n); vec3 light=normalize(vec3(0.45,0.8,0.65));
        float shade=0.32+0.68*max(dot(normal,light),0.0); vec3 color=mix(tint,vec3(1.0,0.67,0.24),float(selected)*0.16)*shade; if(debugMode==1) color=normal*0.5+0.5; if(debugMode==2) color=mix(vec3(0.08,0.4,0.65),vec3(1.0,0.24,0.08),clamp(steps/60.0,0.0,1.0));
        vec4 clip=projectionMatrix*modelViewMatrix*vec4(p,1.0); gl_FragDepthEXT=0.5*(clip.z/clip.w)+0.5;
        gl_FragColor=vec4(color,1.0);
        #include <tonemapping_fragment>
        #include <colorspace_fragment>
      }`,
  });
  return { Material, Proxy: new THREE.BoxGeometry(Size.x * 1.01, Size.y * 1.01, Size.z * 1.01) };
}
export function BindSdfCamera(Mesh, Material) {
  const Point = new THREE.Vector3();
  Mesh.onBeforeRender = (_renderer, _scene, Camera) => {
    Point.setFromMatrixPosition(Camera.matrixWorld);
    Mesh.worldToLocal(Point);
    Material.uniforms.eyeLocal.value.copy(Point);
  };
}
