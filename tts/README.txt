Voices for PLAY TTS in MMB4M

With these your programs speak UK and US English, German, French, Spanish
and Italian. Copy the folder tts into MMBasic's directory. In the terminal,
from the folder you unpacked this to:

  mkdir -p ~/.config/mmbasic
  cp -R tts ~/.config/mmbasic/

If you have a ~/.mmbasic, that is MMBasic's directory, so copy it there.
"mmbasic --help voices" shows the right place on your computer.

Then try it in MMBasic:

  PLAY TTS VOICE "de"
  PLAY TTS "Guten Tag, ich spreche Deutsch."

The voices are gb, us, de, fr, es and it. Each is two files, and you can
leave out the ones you don't want. Without any of them SAM speaks.

The voices are from PicoTTS by SVOX AG, under the Apache License 2.0, see
LICENSE.txt.
