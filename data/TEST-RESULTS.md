# Preview verification

- The data verifier matched all 3,885 English dialogue entries against the source transcript and checked all 1,645,590 audio signatures and the caption bounds. It compared 26 clips byte for byte against independent FFmpeg decoding and confirmed recognition, including Traffic 2 clips. It checked 87 movie cues against the original Bink movie lengths. [Data verification results](verification.json)
- The 32-bit Windows proxy built with warnings treated as errors.
- The runtime integration suite passed under Wine 11.18 on macOS using the subtitle tables extracted from the release ZIP. It verified recognition without premature captions during preloading, playback and seek behavior, duplicate buffers, DirectSoundBuffer8, texture rendering, and graphics state restoration.
- Movie timing tests covered a simulated Bink pause and seek and decoded an actual story movie to verify its frame rate, expected caption, and caption removal when the movie closed.
- An earlier development build reached the game menu under Wine and logged captions for two menu gag recordings.

A full seven-level playthrough, native Windows compatibility, and Lucas Launcher compatibility remain unverified. The data checks verify coverage, recognition samples, and timing bounds. Individual transcript accuracy still needs review.
