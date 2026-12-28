// Fetch the present values every 2 seconds and put them into the page
async function refresh() {
  try {
    const answer = await fetch('/LIVE.P2P');
    if (answer.ok) {
      const now = await answer.json();
      for (const id in now) {
        const place = document.getElementById(id);
        if (place) place.textContent = now[id];
      }
    }
  } catch (e) {
    // the P2 did not answer: try again next time
  }
  setTimeout(refresh, 2000);
}
setTimeout(refresh, 2000);
