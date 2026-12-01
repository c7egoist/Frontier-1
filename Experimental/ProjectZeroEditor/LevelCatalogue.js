// Browser-local, per-project level metadata. Built-in scene data stays immutable.
export const LevelCatalogueKey = project => `Frontier.LevelCatalogue.v1:${encodeURIComponent(project)}`;
export function ReadLevelCatalogue(project) {
  try {
    const value = JSON.parse(localStorage.getItem(LevelCatalogueKey(project)) || '{}');
    return {
      custom: Array.isArray(value.custom) ? value.custom.filter(x => x && typeof x.Id === 'string' && typeof x.Name === 'string') : [],
      names: value.names && typeof value.names === 'object' ? value.names : {},
      deleted: Array.isArray(value.deleted) ? value.deleted.filter(x => typeof x === 'string') : [],
    };
  } catch { return {custom:[], names:{}, deleted:[]}; }
}
export function WriteLevelCatalogue(project, catalogue) {
  localStorage.setItem(LevelCatalogueKey(project), JSON.stringify(catalogue));
}
export const IsKnownLevel = (id, project, builtins) => !id || builtins.some(item => item.Id === id) || ReadLevelCatalogue(project).custom.some(item => item.Id === id);
