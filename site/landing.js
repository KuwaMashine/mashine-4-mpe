// Native controls remain available if script support is disabled.
const cuts = document.querySelectorAll(".cut");
const status = document.getElementById("audio-status");

function formatTime(seconds) {
  const total = Math.max(0, Math.floor(seconds));
  return Math.floor(total / 60) + ":" + String(total % 60).padStart(2, "0");
}

for (const cut of cuts) {
  const audio = cut.querySelector("audio");
  const name = cut.dataset.name;
  const control = document.createElement("div");
  control.className = "cut-control";
  const time = document.createElement("span");
  time.className = "audio-time";
  time.setAttribute("aria-hidden", "true");
  time.textContent = "0:00";
  const button = document.createElement("button");
  button.type = "button";
  button.className = "audition";
  const icon = document.createElement("span");
  icon.className = "play-icon";
  icon.setAttribute("aria-hidden", "true");
  button.append(icon);
  control.append(time, button);

  function showState() {
    const playing = !audio.paused && !audio.ended;
    button.setAttribute("aria-pressed", String(playing));
    button.setAttribute("aria-label", (playing ? "Pause " : "Play ") + name);
    time.textContent = formatTime(audio.currentTime);
  }

  button.addEventListener("click", async () => {
    if (!audio.paused) {
      audio.pause();
      return;
    }
    status.textContent = "";
    for (const other of cuts) {
      if (other !== cut) other.querySelector("audio").pause();
    }
    try {
      await audio.play();
    } catch (error) {
      if (error.name !== "AbortError") status.textContent = "The preview for " + name + " could not play.";
    }
  });
  audio.addEventListener("play", showState);
  audio.addEventListener("pause", showState);
  audio.addEventListener("ended", showState);
  audio.addEventListener("timeupdate", showState);
  audio.hidden = true;
  audio.controls = false;
  cut.append(control);
  showState();
}
