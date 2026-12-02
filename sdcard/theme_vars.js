// Reads a colour (or any value) from the active theme's CSS variables.
function themeVar(name, fallback) {
  const value = getComputedStyle(document.documentElement).getPropertyValue(name).trim();
  return value || fallback;
}
