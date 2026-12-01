import React from 'react';
import { Surface } from './WorkspaceSurface.jsx';

// This is a read-only view of mesh attributes, not the editable unwrap editor.
// Vehicle parts may share tiles; their original UVs are intentionally not repacked.
export function SceneUvView({ Data }) {
  const Paint = (C, W, H) => {
    const Uvs = Data.Uvs;
    let MinU=0, MinV=0, MaxU=2, MaxV=2;
    for (let I=0; I<Uvs.length; I+=2) { MinU=Math.min(MinU,Uvs[I]); MinV=Math.min(MinV,Uvs[I+1]); MaxU=Math.max(MaxU,Uvs[I]); MaxV=Math.max(MaxV,Uvs[I+1]); }
    MinU=Math.floor(MinU); MinV=Math.floor(MinV); MaxU=Math.ceil(MaxU); MaxV=Math.ceil(MaxV);
    const UCount=Math.max(1,MaxU-MinU), VCount=Math.max(1,MaxV-MinV);
    const Scale=Math.min((W-36)/UCount,(H-54)/VCount);
    const Left=(W-UCount*Scale)/2, Top=(H-VCount*Scale)/2;
    const X=(U)=>Left+(U-MinU)*Scale, Y=(V)=>Top+(MaxV-V)*Scale;
    C.fillStyle='#181b1d'; C.fillRect(Left,Top,UCount*Scale,VCount*Scale);
    if (UCount<=20 && VCount<=20) {
      C.font='10px sans-serif'; C.textAlign='left';
      for(let V=MinV;V<MaxV;V++) for(let U=MinU;U<MaxU;U++) {
        const Px=X(U), Py=Y(V+1); C.strokeStyle='#ffffff24'; C.strokeRect(Px+.5,Py+.5,Scale,Scale);
        if(U>=0 && U<10 && V>=0 && Scale>28) { C.fillStyle='#b7c3c7'; C.fillText(String(1001+U+10*V),Px+5,Py+13); }
      }
    }
    C.save(); C.beginPath(); C.rect(Left,Top,UCount*Scale,VCount*Scale); C.clip();
    for (let Tone=0;Tone<8;Tone++) {
      C.beginPath();
      for(let T=0; T<Data.PartIds.length; T++) {
        if(Data.PartIds[T]%8!==Tone) continue;
        const I=T*6; C.moveTo(X(Uvs[I]),Y(Uvs[I+1])); C.lineTo(X(Uvs[I+2]),Y(Uvs[I+3])); C.lineTo(X(Uvs[I+4]),Y(Uvs[I+5])); C.closePath();
      }
      C.strokeStyle=`hsla(${(Tone*137.5)%360} 70% 70% / .55)`; C.lineWidth=.65; C.stroke();
    }
    C.restore();
  };
  return <div className="ws-view ws-view-uv" data-scene-uv-parts={Data.Parts} data-scene-uv-projected={Data.Projected} data-scene-uv-sample={JSON.stringify(Array.from(Data.Uvs.slice(0, 6)))}><div className="ws-pane">
    <span className="ws-pane-label">Scene mesh UVs · {Data.Parts} parts · {Data.Sampled ? 'sampled · ' : ''}{Data.Projected ? 'includes projected parts' : 'source coordinates'} · read-only</span>
    <Surface Paint={Paint} Label="UV layout" Class="ws-uv" />
  </div></div>;
}
