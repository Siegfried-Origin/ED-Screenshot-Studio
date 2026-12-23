"use strict";

const REPOSITORY = "Siegfried-Origin/ED-Screenshot-Studio";
const calm = matchMedia("(prefers-reduced-motion: reduce)");
const clamp = (value, low, high) => Math.min(high, Math.max(low, value));

/* First screen. focus.mp4 plays one loop: everything sharp, commander, ship,
   commander, everything sharp. Each change of focus is a part of this loop,
   and the opposite change is its mirror. */
function setUpFocus(hero) {
  const video = hero.querySelector("video");
  const buttons = hero.querySelectorAll("[data-to]");
  const FRAME = 1 / 30;
  const PARTS = {
    "sharp>commander": [0, 44],
    "commander>ship": [45, 103],
    "ship>commander": [104, 162],
    "commander>sharp": [163, 207],
  };
  const STILLS = { sharp: 0, commander: 44, ship: 103 };
  let at = "commander";
  let run = 0;
  let playing = null;

  const show = (name) => {
    hero.dataset.at = name;
    for (const button of buttons) {
      if (button.hasAttribute("aria-pressed")) button.setAttribute("aria-pressed", String(button.dataset.to === name));
    }
  };

  const seek = (frame) => new Promise((resolve) => {
    video.addEventListener("seeked", resolve, { once: true });
    video.currentTime = (frame + 0.5) * FRAME;
  });

  const play = async (from, to, id) => {
    const [first, last] = PARTS[`${from}>${to}`];
    let start = first;
    if (playing) {
      // Interrupted: goes on, or comes back, from the image on the screen.
      const [begin, end] = PARTS[`${playing.from}>${playing.to}`];
      const frame = clamp(Math.round(video.currentTime / FRAME), begin, end);
      start = playing.to === to ? frame : first + end - frame;
    }
    playing = { from, to };
    await seek(start);
    if (id !== run) return;
    await video.play().catch(() => {});
    await new Promise((resolve) => {
      const watch = () => {
        if (id !== run) return resolve();
        if (video.paused || video.currentTime >= last * FRAME) {
          video.pause();
          return resolve();
        }
        requestAnimationFrame(watch);
      };
      watch();
    });
    if (id !== run) return;
    playing = null;
    at = to;
    await seek(last);
  };

  const go = async (to) => {
    if (to === hero.dataset.at && hero.classList.contains("ready")) return;
    const id = ++run;
    show(to);
    video.pause();
    hero.classList.add("ready");
    if (calm.matches) {
      at = to;
      await seek(STILLS[to]);
      return;
    }
    // The focus moves along this line, one step at a time.
    const line = ["sharp", "commander", "ship"];
    const target = line.indexOf(to);
    if (playing) {
      const from = line.indexOf(playing.from);
      const next = line.indexOf(playing.to);
      const onward = next > from ? target >= next : target <= next;
      await (onward ? play(playing.from, playing.to, id) : play(playing.to, playing.from, id));
    }
    while (id === run && at !== to) {
      const place = line.indexOf(at);
      await play(at, line[place + Math.sign(target - place)], id);
    }
  };

  const wait = (ms) => new Promise((resolve) => setTimeout(resolve, ms));

  // Shows the change once, unless the visitor is faster.
  const demo = async () => {
    await wait(1200);
    for (const to of ["ship", "commander"]) {
      if (touched || calm.matches || document.hidden || scrollY > innerHeight / 2) return;
      await go(to);
      await wait(900);
    }
  };

  let touched = false;
  for (const button of buttons) {
    button.addEventListener("click", () => {
      touched = true;
      go(button.dataset.to);
    });
  }

  show("commander");
  const start = async () => {
    await seek(STILLS.commander);
    if (touched) return;
    hero.classList.add("ready");
    demo();
  };
  if (video.readyState >= 2) start();
  else video.addEventListener("loadeddata", start, { once: true });
}

/* Images of a sequence, drawn on a canvas. show(0..1) blends two neighbours. */
function createSequence(element) {
  const count = Number(element.dataset.count);
  const canvas = document.createElement("canvas");
  const context = canvas.getContext("2d");
  const images = [];
  let position = 0;

  const draw = () => {
    const place = position * (count - 1);
    const index = Math.floor(place);
    const ready = (image) => image && image.complete && image.naturalWidth;
    if (!ready(images[index])) return;
    if (!canvas.isConnected) {
      canvas.width = images[index].naturalWidth;
      canvas.height = images[index].naturalHeight;
      element.append(canvas);
    }
    context.globalAlpha = 1;
    context.drawImage(images[index], 0, 0);
    if (place > index && ready(images[index + 1])) {
      context.globalAlpha = place - index;
      context.drawImage(images[index + 1], 0, 0);
    }
  };

  // Loads the images when the section gets close.
  new IntersectionObserver((entries, observer) => {
    if (!entries.some((entry) => entry.isIntersecting)) return;
    observer.disconnect();
    for (let i = 0; i < count; i++) {
      images[i] = new Image();
      images[i].onload = draw;
      images[i].src = `${element.dataset.frames}${String(i + 1).padStart(2, "0")}.webp`;
    }
  }, { rootMargin: "120% 0px" }).observe(element);

  return {
    show(value) {
      position = clamp(value, 0, 1);
      draw();
    },
  };
}

/* The focus goes from the pilot to the station with the scroll. */
function setUpTravel(section) {
  const sequence = createSequence(section.querySelector(".sequence"));
  const [first, second] = section.querySelectorAll(".say");
  // Where to look on an upright screen, which only shows a part of the image.
  const PILOT = 20;
  const STATION = 74;
  let waiting = false;

  const update = () => {
    waiting = false;
    if (calm.matches) {
      sequence.show(1);
      section.style.setProperty("--x", `${STATION}%`);
      return;
    }
    const box = section.getBoundingClientRect();
    const done = clamp(-box.top / (box.height - innerHeight), 0, 1);
    const focus = clamp((done - 0.2) / 0.55, 0, 1);
    sequence.show(focus);
    section.style.setProperty("--x", `${PILOT + (STATION - PILOT) * focus}%`);
    first.style.setProperty("--o", 1 - clamp((done - 0.25) / 0.15, 0, 1));
    second.style.setProperty("--o", clamp((done - 0.55) / 0.15, 0, 1));
  };
  const request = () => {
    if (!waiting) requestAnimationFrame(update);
    waiting = true;
  };
  addEventListener("scroll", request, { passive: true });
  addEventListener("resize", request);
  update();
}

/* The exposure slider. It comes down by itself the first time. */
function setUpStar(section) {
  const sequence = createSequence(section.querySelector(".sequence"));
  const slider = section.querySelector("input");
  let touched = false;
  const update = () => sequence.show(1 - slider.value / 100);

  slider.step = "any";
  slider.addEventListener("input", () => {
    touched = true;
    update();
  });
  update();

  new IntersectionObserver((entries, observer) => {
    if (!entries.some((entry) => entry.isIntersecting)) return;
    observer.disconnect();
    if (calm.matches) return;
    const from = performance.now() + 700;
    const step = (now) => {
      if (touched) return;
      const t = clamp((now - from) / 2600, 0, 1);
      slider.value = 100 - 85 * (t * t * (3 - 2 * t));
      update();
      if (t < 1) requestAnimationFrame(step);
    };
    requestAnimationFrame(step);
  }, { threshold: 0.6 }).observe(section);
}

function setUpCompare(element) {
  const slider = element.querySelector("input");
  const update = () => element.style.setProperty("--p", `${slider.value}%`);
  slider.step = "any";
  slider.addEventListener("input", update);
  update();
}

/* Short videos: once when they come into view, then on demand. */
function setUpClip(video) {
  const replay = () => {
    video.currentTime = 0;
    video.play().catch(() => {});
  };
  video.addEventListener("click", replay);
  video.addEventListener("pointerenter", (event) => {
    if (event.pointerType === "mouse" && video.paused && !calm.matches) replay();
  });
  new IntersectionObserver((entries, observer) => {
    if (!entries.some((entry) => entry.isIntersecting)) return;
    observer.disconnect();
    if (!calm.matches) replay();
  }, { threshold: 0.7 }).observe(video);
}

/* Nothing is asked to YouTube before the click. */
function setUpPlayer(player) {
  player.querySelector("button").addEventListener("click", () => {
    const frame = document.createElement("iframe");
    frame.src = `https://www.youtube-nocookie.com/embed/${player.dataset.video}?autoplay=1&rel=0`;
    frame.title = player.dataset.title;
    frame.allow = "autoplay; encrypted-media; fullscreen; picture-in-picture";
    frame.referrerPolicy = "strict-origin-when-cross-origin";
    player.replaceChildren(frame);
    frame.focus();
  });
}

/* Links straight to the files of the latest release. Without an answer from
   GitHub, the buttons keep leading to the page of the release. */
async function setUpRelease(info) {
  try {
    const answer = await fetch(`https://api.github.com/repos/${REPOSITORY}/releases/latest`);
    if (!answer.ok) return;
    const release = await answer.json();
    const link = (name, extension) => {
      const file = release.assets.find((asset) => asset.name.toLowerCase().endsWith(extension));
      if (!file) return;
      const button = document.querySelector(`[data-release="${name}"]`);
      button.href = file.browser_download_url;
      button.hidden = false;
    };
    link("windows", ".exe");
    link("linux", ".appimage");
    info.textContent = `${info.dataset.label} ${release.tag_name.replace(/^v/, "")}`;
  } catch {
    // Offline, or too many requests: the links of the page still work.
  }
}

/* Current section in the summary of the guide. */
function setUpSummary(summary) {
  const links = [...summary.querySelectorAll("a")];
  const sections = links.map((link) => document.querySelector(link.hash));
  let shown;
  const update = () => {
    const end = innerHeight + scrollY >= document.documentElement.scrollHeight - 4;
    const index = end ? sections.length - 1 : sections.findLastIndex((section) => section.getBoundingClientRect().top < 160);
    links.forEach((link, i) => (i === index ? link.setAttribute("aria-current", "true") : link.removeAttribute("aria-current")));
    if (index === shown) return;
    shown = index;
    const link = links[Math.max(index, 0)];  // on a narrow screen, the contents scroll sideways
    summary.scrollTo({ left: link.offsetLeft - (summary.clientWidth - link.offsetWidth) / 2 });
  };
  addEventListener("scroll", update, { passive: true });
  update();
}

const setUp = (selector, build) => document.querySelectorAll(selector).forEach(build);
setUp("[data-focus]", setUpFocus);
setUp("[data-travel]", setUpTravel);
setUp("[data-star]", setUpStar);
setUp(".compare", setUpCompare);
setUp("[data-once]", setUpClip);
setUp("[data-video]", setUpPlayer);
setUp("[data-release-info]", setUpRelease);
setUp(".toc", setUpSummary);
