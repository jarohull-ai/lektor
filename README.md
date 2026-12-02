# Lektor

Native Omarchy desktop app (Qt 6 Quick + C++) for turning pasted book chapters or excerpts into high-quality narrated `.mp3` parts, `.srt` subtitles for YouTube Shorts, and combined `.m4b` / `.mp3` audiobooks using free `edge-tts` neural voices, local offline **Piper TTS** models (such as Polish **Bass High** / **Bass Medium**), and `ffmpeg`.

## Features

- Paste any chapter or excerpt (or import `.txt` / `.md`) and generate an `.mp3` with Polish (`Marek`, `Zofia`, or local offline Piper `Bass High` / `Bass Medium`) and multilingual neural voices.
- **Auto-discovered local Piper voices**: drop any `.onnx` + `.onnx.json` Piper model into `~/.local/share/lektor/voices/` and it appears automatically in the voice picker (100% offline).
- **YouTube Shorts mode**: automatically splits long text on sentence boundaries into ~55-second parts (`_cz01.mp3`, `_cz02.mp3`, …) with synchronized `.srt` captions.
- **Built-in player**: listen to saved parts directly inside the app before publishing or merging.
- **Audiobook builder**: reorder and combine selected parts into one `.m4b` audiobook (with chapter markers) or a single `.mp3` via `ffmpeg`.
- Follows the Omarchy theme accent, Hyprland corner rounding, and Omarchy language (`en`, `pl`) live.

## Shortcuts

| Key | Action |
| --- | --- |
| `Ctrl+Enter` | Generate audio from text |
| `Space` | Play / pause selected clip (outside text fields) |
| `Ctrl+M` | Combine selected parts into audiobook |
| `Ctrl+I` | Import `.txt` chapter file |
| `Ctrl+O` | Open output folder |
| `?` | Toggle shortcuts overlay |
| `Q` / `Ctrl+Q` | Quit Lektor |

## Build & Install

```sh
uv tool install edge-tts
./bin/build
./bin/test
./bin/install
```
