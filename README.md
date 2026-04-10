# YouTube Transcript CLI (C)

A small macOS-first CLI that fetches YouTube captions and prints plain text (no timestamps), with an optional clipboard copy step.

## Build

```bash
make
```

## Run

```bash
./ytx
```

```bash
./ytx "https://www.youtube.com/watch?v=VIDEO_ID"
```

```bash
./ytx --lang en --copy "https://youtu.be/VIDEO_ID"
```

## Options

- `--lang <code>`: Preferred language code (default: `en`).
- `--copy`: Copy transcript to clipboard automatically.
- `--no-copy`: Skip the clipboard prompt.

## Notes

- Captions must exist on the video for this to work.
- Clipboard support uses `pbcopy` on macOS.
- This implementation parses caption track URLs from the YouTube watch page and then fetches the caption XML.
