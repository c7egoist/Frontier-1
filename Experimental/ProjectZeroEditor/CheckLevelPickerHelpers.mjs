export async function pickLevel(page, id) {
  await page.getByRole('button', {name:'Switch level'}).click();
  await page.locator(`[data-level-id="${id || 'scene'}"]`).click();
}
