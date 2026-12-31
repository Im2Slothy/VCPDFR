// Real numbers only: how many are playing, when anybody is, then downloads by GitHub's count. Nothing at all before that.
const line = document.getElementById("live");
let downloads = 0;
async function get(url) {
  const answer = await fetch(url, { cache: "no-store" });
  if (!answer.ok) throw answer.status;
  return answer.json();
}
async function show() {
  const { now } = await get(line.dataset.url).catch(() => ({}));
  const parts = [];
  if (Number.isInteger(now) && now > 0) parts.push(now.toLocaleString("en-US") + " playing right now");
  if (downloads > 0) parts.push(downloads.toLocaleString("en-US") + (downloads === 1 ? " GitHub download" : " GitHub downloads"));
  line.textContent = parts.join(" · ");
  line.hidden = !parts.length;
}
get(line.dataset.releases)
  .then(all => {
    for (const one of all) for (const file of one.assets) downloads += file.download_count;
    const files = all.length ? all[0].assets : [];
    const zip = files.find(file => /^VCPDFR-.*\.zip$/i.test(file.name) && !/source/i.test(file.name));
    if (!zip) return;
    for (const link of document.querySelectorAll("[data-get]")) {
      link.href = zip.browser_download_url;
      if (link.firstElementChild) link.firstElementChild.textContent = "Download";
    }
  })
  .catch(() => {})
  .then(show);
setInterval(() => document.hidden || show(), 60000);
