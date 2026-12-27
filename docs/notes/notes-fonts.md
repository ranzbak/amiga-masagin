# Fonts (checked 2026-12-27)
- The port needs no DIN font file. All text in the scenes was already converted to paths in the SVGs. The only live text ("<3", four times) is in 08_itsallright/talk.svg, which no script uses, and svgmesh.py ignores <text> anyway.
- Never copy masagin-source/masagin/fonts/ (FF DIN, commercial, FSI/FontFont EULA) into this repo.
- New text of our own (start card, port credits, F1 counter): DINish 4.007, SIL Open Font License 1.1, https://github.com/playbeing/dinish . Files: ~/.cache/masagin/fonts/dinish/, licence ~/.cache/masagin/fonts/OFL-dinish.txt (ship it if the font file goes in the repo).
- At equal cap height DINish is 4-6 % narrower than DINOT; x-height 3-7 % larger. Barlow (OFL) is closer in width (within 3 %) but its letters look less like DIN and its Black is 12 % heavier.
