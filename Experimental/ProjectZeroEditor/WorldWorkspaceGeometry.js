import * as THREE from 'three';

// Lightweight, deterministic examples, not native landscape or spline systems.
export function WorldWorkspaceGeometry(Row, Values = {}) {
  const valid = (value, fallback) => Array.isArray(value) && value.length === 3 && value.every(n => Number.isFinite(+n)) ? value.map(Number) : fallback;
  let mesh;
  if (Row.Panel === 'landscape') {
    const geometry = new THREE.PlaneGeometry(5, 4, 40, 32);
    geometry.rotateX(-Math.PI / 2);
    const position = geometry.attributes.position;
    for (let i=0; i<position.count; i++) {
      const x=position.getX(i), z=position.getZ(i);
      position.setY(i, .05 + .85 * Math.exp(-((x-.3)**2/1.5 + (z+.2)**2/1.2)) + .18 * (1+Math.cos(x*2)) * Math.exp(-(z*z)/2));
    }
    geometry.computeVertexNormals();
    mesh = new THREE.Mesh(geometry, new THREE.MeshStandardMaterial({color:'#68865c', roughness:.95, side:THREE.DoubleSide}));
  } else if (Row.Panel === 'spline') {
    const points = [[-2,0,0],[-1,.35,-.7],[.5,.5,.5],[2,.15,-.3]].map(p=>new THREE.Vector3(...p));
    mesh = new THREE.Mesh(new THREE.TubeGeometry(new THREE.CatmullRomCurve3(points), 80, .045, 8, false), new THREE.MeshStandardMaterial({color:'#70bce7',roughness:.45}));
  } else return null;
  const fallback = Row.Panel === 'landscape' ? [0,0,-5] : [0,.15,-2.5];
  mesh.position.set(...valid(Values.Position, fallback));
  mesh.rotation.set(...valid(Values.Rotation, [0,0,0]).map(n=>n*Math.PI/180));
  mesh.scale.set(...valid(Values.Scale, [1,1,1]));
  mesh.castShadow = mesh.receiveShadow = true;
  mesh.userData.componentId = Row.Id;
  mesh.userData.worldWorkspaceExample = true;
  return mesh;
}
