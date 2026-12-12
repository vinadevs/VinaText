/* Original website copyright (c) 2023 nagakura1998. */
'use strict';

const appearance = document.querySelector('#appearance');
appearance.value = document.documentElement.dataset.appearance || 'system';
appearance.parentElement.hidden = false;
appearance.addEventListener('change', () => {
  const preference = appearance.value;
  if (preference === 'system') delete document.documentElement.dataset.appearance;
  else document.documentElement.dataset.appearance = preference;
  try { localStorage.setItem('vinatext-appearance', preference); } catch {}
});

const menu = document.querySelector('.menu-toggle');
const navigation = document.querySelector('#navigation');
const compact = matchMedia('(max-width: 65rem)');

function syncMenu(open = false) {
  menu.hidden = !compact.matches;
  menu.setAttribute('aria-expanded', String(open));
  navigation.hidden = compact.matches && !open;
}

syncMenu();
compact.addEventListener('change', () => syncMenu());
menu.addEventListener('click', () => syncMenu(navigation.hidden));
navigation.addEventListener('click', (event) => {
  if (!compact.matches || !event.target.closest('a')) return;
  if (event.target.hash) {
    const destination = document.getElementById(event.target.hash.slice(1));
    if (destination) {
      destination.tabIndex = -1;
      destination.focus({ preventScroll: true });
    }
  }
  syncMenu();
});
document.querySelector('.header-inner').addEventListener('keydown', (event) => {
  if (event.key === 'Escape' && compact.matches && !navigation.hidden) {
    syncMenu();
    menu.focus();
  }
});

const palettePicker = document.querySelector('#palette-picker');
const paletteList = document.querySelector('#palette-list');
const swatches = [...paletteList.querySelectorAll('.swatch')];
swatches.forEach((swatch, index) => {
  palettePicker.add(new Option(swatch.querySelector('strong').textContent, String(index)));
});
function showPalette() {
  swatches.forEach((swatch, index) => { swatch.hidden = index !== palettePicker.selectedIndex; });
}
palettePicker.addEventListener('change', showPalette);
showPalette();
paletteList.dataset.enhanced = '';
palettePicker.parentElement.hidden = false;


const formatFilter = document.querySelector('#format-filter');
const formatRows = [...document.querySelectorAll('tr[data-category]')];
for (const category of new Set(formatRows.map(row => row.dataset.category))) {
  formatFilter.add(new Option(category, category));
}
formatFilter.addEventListener('change', () => {
  for (const row of formatRows) {
    row.hidden = !!formatFilter.value && row.dataset.category !== formatFilter.value;
  }
});
formatFilter.parentElement.hidden = false;
