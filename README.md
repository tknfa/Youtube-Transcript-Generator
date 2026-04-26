# YouTube Transcript CLI (C)

A macOS-first command-line tool written in C that extracts plain-text transcripts from YouTube videos using `yt-dlp`.

![Transcript Gen Screenshot](assets/transcript-gen-screenshot.png)

## About

This project lets you paste a YouTube link, fetch the transcript, print the transcript directly in the terminal, and optionally copy the result to your clipboard.

- Built in `C`
- Uses `yt-dlp` as the subtitle extraction backend
- Outputs transcript text without timestamps
- Supports direct URL input or interactive terminal input
- Includes optional clipboard copy support on macOS through `pbcopy`

## Here's How This App Can Help You

- Pull transcripts quickly for note-taking, studying, or content review
- Save time when you need the text from a video without manually opening YouTube transcripts
- Copy transcript output straight into documents, summaries, or prompts
- Use it as a lightweight CLI workflow for automation and scripting

## Requirements

Install `yt-dlp`:

```bash
brew install yt-dlp
```

## How To Run

From the project directory:

```bash
cd "/Users/devinkane/Youtube Transcript Generator"
make
```

Run interactively:

```bash
./ytx
```

Run with a YouTube URL:

```bash
./ytx "https://www.youtube.com/watch?v=VIDEO_ID"
```

Run and skip the clipboard prompt:

```bash
./ytx --no-copy "https://www.youtube.com/watch?v=VIDEO_ID"
```

Run the Rick Astley example used during testing:

```bash
./ytx --no-copy "https://www.youtube.com/watch?v=dQw4w9WgXcQ&list=RDdQw4w9WgXcQ&start_radio=1"
```

## Options

- `--lang <code>`: Preferred subtitle language, default is `en`
- `--copy`: Copy the transcript to the clipboard automatically
- `--no-copy`: Skip the clipboard prompt

## Notes

- Captions or auto-generated subtitles must exist for the video
- The CLI creates a temporary subtitle download, converts it to plain text, and prints the result
- Clipboard support currently targets macOS with `pbcopy`
