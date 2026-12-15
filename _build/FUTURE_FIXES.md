# Future fixes

Things found and put off, newest first. Each one: what happens, what is known, where to start.

- **Freestyle solo sparks stay on screen.** After a freestyle guitar solo ends, the strikeline's sparks keep showing
  after the final note, with no fret held and auto strum off. Not looked into yet. Workaround: turn off Freestyle
  Solos in the game's Options. Start with the game's code that ends a freestyle solo and stops the gem smasher's
  particles.
- **Custom characters: blinking and lip-sync.** First try in (character_mods.cpp, WithFaceBones): the costume's
  skeleton gets the hidden head's face bones and the face is weighted to them. To check in game: does the character
  blink and move its mouth; is the face still in place at rest. If the face doesn't move, the game may animate face
  bones on the head piece only.
- **Custom characters: hair swing.** The hair's accessory bones follow the head stiffly; the costume's own swing bones
  could take them.
- **Custom characters: mods without their own skeleton** (no `.ske.xen`, e.g. Lightning McQueen) can't be fitted.
- **Custom characters: about ten at once**, one costume each; adding new costumes instead of replacing would lift it.
- **Venue port** (Guitar Hero World Tour: Definitive Edition's "Backyard Bash"): on hold.
- **Settings: Reset per card.** The one-page Settings has no Reset (X) for a category.

## Auto venue, band animation and lip-sync for converted Clone Hero songs (back burner)
ForgeTool CloneHeroConverter: generate [idle]/[play]/[intense]/[mellow]/[play_solo] events per part (ExtractPlayerIntensities reads them), a VENUE track of camera cuts and lighting (ExtractVenueAnims), and visemes from the vocal notes in place of EmptyLipsync. Charts with their own keep theirs.
