import React, {useEffect, useRef} from 'react';
import {LobbyGeometryInfo, LobbyMaterialSlots} from './LobbyData.js';

// A small shaded, depth-sorted view of the real exported triangles. CPU canvas
// keeps dozens of outliner thumbnails from creating dozens of WebGL contexts.
const cache=new Map();
export default function LobbyThumbnail({id, subject, size=32}) {
 const ref=useRef(null);
 useEffect(()=>{
  const key=id+':'+subject;
  let image=cache.get(key);
  if(!image) {
   const info=LobbyGeometryInfo(id,subject);if(!info)return;
   const p=info.positions,b=info.bounds,c=document.createElement('canvas');c.width=128;c.height=128;
   const ctx=c.getContext('2d');ctx.clearRect(0,0,128,128);
   const project=(x,y,z)=>[(x-z)*.707,y*.9-(x+z)*.3,(x+z)*.5+y*.55];
   const corners=[];for(const x of [b.min.x,b.max.x])for(const y of [b.min.y,b.max.y])for(const z of [b.min.z,b.max.z])corners.push(project(x,y,z));
   const minX=Math.min(...corners.map(v=>v[0])),maxX=Math.max(...corners.map(v=>v[0])),minY=Math.min(...corners.map(v=>v[1])),maxY=Math.max(...corners.map(v=>v[1]));
   const scale=Math.min(110/Math.max(.001,maxX-minX),105/Math.max(.001,maxY-minY));
   const triangles=[], step=Math.max(1,Math.ceil(p.count/3/4000)),slots=LobbyMaterialSlots(id,subject); let group=0;
   for(let i=0;i<p.count;i+=3*step){
    while(group+1<info.groups.length && i>=info.groups[group].start+info.groups[group].count)group++;
    const v=[0,1,2].map(k=>project(p.getX(i+k),p.getY(i+k),p.getZ(i+k)));
    const n=info.normals, light=Math.max(.32,Math.min(1.15,.55+Math.abs(n.getX(i)*.35+n.getY(i)*.78+n.getZ(i)*.3)*.6));
    triangles.push({v,light,colour:slots[info.groups[group]?.materialIndex||0]?.hex||'#78928c'});
   }
   triangles.sort((a,b)=>a.v.reduce((s,v)=>s+v[2],0)-b.v.reduce((s,v)=>s+v[2],0));
   ctx.strokeStyle='#a9c0b422';ctx.lineWidth=.35;
   for(const tri of triangles){const rgb=tri.colour.match(/[0-9a-f]{2}/gi).map(x=>Math.min(255,Math.round(parseInt(x,16)*tri.light)));ctx.fillStyle=`rgb(${rgb.join(',')})`;ctx.beginPath();tri.v.forEach((v,i)=>{const x=64+(v[0]-(minX+maxX)/2)*scale,y=64-(v[1]-(minY+maxY)/2)*scale;i?ctx.lineTo(x,y):ctx.moveTo(x,y)});ctx.closePath();ctx.fill();ctx.stroke();}
   image=c.toDataURL();cache.set(key,image);
  }
  if(ref.current)ref.current.src=image;
 },[id,subject]);
 return <img ref={ref} className="lobby-thumbnail" width={size} height={size} alt="" title="Geometry thumbnail"/>;
}
