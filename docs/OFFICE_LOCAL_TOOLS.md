# MAD BOY PRAKASH Office local tools

Run PowerShell on the Windows 10/11 x64 PC where the VST/standalone app will run:

\`\`\`powershell
Set-ExecutionPolicy -Scope CurrentUser RemoteSigned
.\scripts\setup-office-tools.ps1
\`\`\`

The setup script uses WinGet to install Poppler, Tesseract and Pandoc, downloads English/Hindi/Odia Tesseract language data, downloads the official whisper.cpp Windows CPU CLI and a local multilingual Whisper model, and adds tool folders to the current-user PATH. Restart FL Studio and MAD BOY PRAKASH after installation.

Choose a larger model when system RAM and disk space permit:

\`\`\`powershell
.\scripts\setup-office-tools.ps1 -WhisperModel large-v3
\`\`\`

The large-v3 model is a multi-gigabyte download. Odia speech recognition quality depends on the model and recording; validate transcripts with native speakers before treating them as ground truth. Audio/PDF content is processed locally; the script does not upload it to a cloud service.

## Commands

- PDF text: \`pdftotext -layout input.pdf output.txt\`
- OCR: \`tesseract image.png output-base -l eng+hin+ori\`
- Transcription: \`whisper-cli -m <model-path> -f audio.wav -otxt\`

No local tools or models are bundled inside the VST.


## Verification and limitations

BOSS-3 audio analysis samples up to eight distributed 30-second windows across the uploaded recording instead of analysing only the opening minute. This improves whole-song coverage, but it remains a first-pass pitch/pulse estimator; it does not provide polyphonic transcription, source separation or verified tala recognition.

After installation, open a fresh PowerShell window and run `pdftotext -v`,
`tesseract --list-langs`, `pandoc --version`, and `whisper-cli --help`.
Confirm that `eng`, `hin`, and `ori` appear in the Tesseract language list
and that the selected Whisper model exists under the local models directory.
The installer runs on the user's Windows PC; GitHub CI cannot prove that these
machine-local binaries or models are installed on that PC.

The built-in audio analyzer is a first-pass offline estimator (autocorrelation,
spectral peak candidates and envelope periodicity over a bounded window). It
does not perform source separation, polyphonic transcription, beat tracking,
or verified tala recognition. Treat estimates as review aids, not ground truth.
