# Web site

Presentation and guide of ED Screenshot, as plain HTML, CSS and JavaScript:
nothing to build. To see it locally: `python -m http.server` in this folder.

- `index.html` and `guide.html` are in English, the same pages in `fr` are in
  French. A change of text or structure has to be made in both languages.
- The YouTube video is the `data-video` attribute of `index.html`, and the link
  below it. Each language has its own.
- `js/main.js` finds the files of the latest release through the GitHub API. The
  Linux button appears by itself when a release has an `.AppImage`.
- `media/focus.mp4` holds the four changes of focus of the first screen: the
  frames where each one starts are in `setUpFocus`, in `js/main.js`.
- The Archivo font is under the SIL Open Font License, see `fonts/OFL.txt`.

The *Publish the web site* workflow puts it on GitHub Pages, when started by hand.
