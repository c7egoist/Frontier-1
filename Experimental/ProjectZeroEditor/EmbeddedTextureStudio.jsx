// Texture Studio's actual layer and inspector UI, hosted in Project Zero docks.
// Its authoring document is deliberately a separate local draft until scene
// mesh rendering and material application have been integrated.
import React, { useState } from 'react';
import TexturePaintStudio from '../TextureStudio/src/TexturePaintStudio.jsx';
import { materials } from '../TextureStudio/src/materials.js';

export default function EmbeddedTextureStudio({ Subject, Project, Targets, OpenWorkspace, OnDocumentName }) {
  const [params, setParams] = useState(materials[0]);
  const [thumbs, setThumbs] = useState({});
  const [tab, setTab] = useState('material');
  const workspace = {
    params, selected: params, setParams, update: (key, value) => setParams(p => ({...p, [key]: value})),
    selectMaterial: setParams, materials, thumbs, setThumbs, favorites: [], toggleFavorite: () => {},
    tab, setTab, openWorkspace: () => {}, savePreset: () => false,
  };
  return <TexturePaintStudio
    materialWorkspace={workspace}
    onWorkspace={(id) => { if (id === 'baking') OpenWorkspace('bake'); }}
    onClose={() => {}}
    onEditStamp={() => {}}
    embedded={{ left: Targets.Left, right: Targets.Right, header: Targets.Header,
      subjectName: Subject.Name, onDocumentName: OnDocumentName, storageKey: 'Frontier.ProjectZero.TextureStudioDraft.v1:' + encodeURIComponent(Project) + ':' + encodeURIComponent(Subject.Id) }}
  />;
}
