# Asciiquarium in C
This is a small project of mine where I tried vibe-coding a port of the asciiquarium perl program to c using codex. Asciiquarium heavily builds upon the Perl Animation library, so this library needed to be ported aswell. Both Asciiquarium and the Animation library depend upon curses, this program does too (but it ofcourse uses the curses c library and not the perl one).

## Notes
The program works, but is not identical to the perl one. There a bunch of small issues that still need ironing out.

## Usage
Simply run `make`, this will create `asciiquarium` binary.

