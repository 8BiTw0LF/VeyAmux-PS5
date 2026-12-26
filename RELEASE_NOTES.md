VeyAmux now runs on a real console: a PS5 Pro with firmware 14.42, with Mr. Boom as the first game.

- **Update from inside VeyAmux:** *Settings → Update VeyAmux*. It fetches the new version, closes, updates and opens again by itself; settings, games and saves stay. *Get test versions* (off by default) takes the newest test build too.
- **The installer works with NanoDNS** and brings its own HTTPS. Send `VeyAmux-Installer.elf` to port 9021 to install or update; your settings, games and saves stay.
- **The buttons' symbols** (cross, circle, square, triangle) sit in the middle of their buttons, and every icon is centred.
- **Text on the front page** no longer leaves a single word on the last line. *Language* has a globe.
- **Test: frame generation in PS5 games.** Pick a game under *Games* and set *Frame generation* before it starts; the choice is kept for each game. It is being built: VeyAmux connects to the game and measures its pictures, but adds none yet. Without it, VeyAmux does not touch the game. Not for PS4 games yet.

Most cores and the base PS5 have not been tried on a console yet. If something fails, please send `/data/veyamux/veyamux.log`.
No games, BIOS files, firmware or keys are included. Not made or endorsed by Sony Interactive Entertainment.
