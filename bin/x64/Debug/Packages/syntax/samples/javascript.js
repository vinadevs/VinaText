// JavaScript sample
const re = /ab+c/gi;
class Counter {
  #count = 0;
  increment() { return ++this.#count; }
}
async function load(url) {
  const response = await fetch(`${url}/data`);
  return response.ok ? response.json() : null;
}
