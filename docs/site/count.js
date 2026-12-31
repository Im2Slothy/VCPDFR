// Real numbers only: downloads by GitHub's count, and players on duty once there are 5. Nothing at all before that.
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
  if (downloads > 0) parts.push(downloads.toLocaleString("en-US") + (downloads === 1 ? " GitHub download" : " GitHub downloads"));
  if (Number.isInteger(now) && now >= 5) parts.push(now + " on duty right now");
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
