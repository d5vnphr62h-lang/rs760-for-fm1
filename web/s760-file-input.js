export function takeSelectedFiles(input) {
  const files = Array.from(input?.files ?? []);
  if (input) input.value = '';
  return files;
}
