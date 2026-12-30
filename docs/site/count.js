// The live player count. Shows the counter's real number, or nothing at all.
const line = document.getElementById("live");
async function show() {
  try {
    const answer = await fetch(line.dataset.url, { cache: "no-store" });
    const { now } = await answer.json();
    if (!Number.isInteger(now) || now < 0) throw 0;
    line.querySelector("b").textContent = now;
    line.hidden = false;
  } catch {
    line.hidden = true;
  }
}
show();
setInterval(() => document.hidden || show(), 60000);
