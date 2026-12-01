// Captured from the editor's browser viewport; refresh with CaptureLevelPreviews.mjs.
import scene from './LevelPreviews/scene.jpg';
import lobby1 from './LevelPreviews/lobby-1.jpg';
import lobby2 from './LevelPreviews/lobby-2.jpg';
import lobby3 from './LevelPreviews/lobby-3.jpg';
import training from './LevelPreviews/training-arena.jpg';
import thunderdrome from './LevelPreviews/thunderdrome.jpg';
export const DefaultLevelPreviews = { '':scene, 'lobby-1':lobby1, 'lobby-2':lobby2, 'lobby-3':lobby3, 'training-arena':training, thunderdrome };
export const LevelPreviewKey = (project, id) => `Frontier.LevelPreview.v1:${encodeURIComponent(project)}:${encodeURIComponent(id || 'scene')}`;
export function ReadLevelPreview(project, id) {
  try { const value=localStorage.getItem(LevelPreviewKey(project,id)); return value?.startsWith('data:image/jpeg;base64,') ? value : null; } catch { return null; }
}
