VeyAmux now runs on a real console: a PS5 Pro with firmware 14.42, with Mr. Boom as the first game.

- **Update from inside VeyAmux:** *Settings → Update VeyAmux*. It fetches the new version, closes, updates and opens again by itself; settings, games and saves stay. *Get test versions* (off by default) takes the newest test build too.
- **Jellyfin and Plex in VeyAmux itself**, under *Streaming*, as in VeyAmux for Linux: your libraries with posters, going on where you left, skipping the intro, the next episode, sounds and subtitles. VeyAmux finds a Jellyfin server on your network and signs in with Quick Connect; Plex with a code at plex.tv/link. A film's 24 pictures a second become as many as the screen shows, made by VeyAmux's own frame generation. HDR films are shown in SDR.
- **Films are decoded by the console's own video chip:** H.264, HEVC (also 10-bit) and VP9 up to 4K. AV1, and anything the chip refuses, is decoded by the processor, from the same place in the film.
- **Surround sound in films:** 5.1 and 7.1, or *virtual surround* for headphones, which places the speakers around your head. Choose under *Settings → Film sound*, or with up and down during a film.
- **RetroAchievements** in the retro games: sign in under *Settings*. Achievements work in softcore, so saved states stay on. Your password is sent once and not kept.
- **Netplay** for two in the retro games, from the menu in a game: one hosts, the other joins with the host's address. It works between two PS5s, and with VeyAmux on Linux when both have the same version of the emulator and the same game file.
- **Moonlight in VeyAmux itself**, under *Remote Play*: the games on your PC, from Sunshine. VeyAmux finds the PC on your network, wakes it, and is paired with four digits. Up to 4K and 120 frames a second in H.264 or HEVC, decoded by the console's video chip, with VeyAmux's own frame generation between the pictures, stereo or 7.1 sound, four controllers, rumble and adaptive triggers. Hold the touch pad for the menu.
- **Remote Play and Streaming** on the front page. For Xbox Cloud Gaming, GeForce NOW and YouTube VeyAmux opens the console's apps for now, and says where a missing one comes from. *Settings* is on the Options button now.
- **VeyAmux's own frame generation everywhere**: the test and the retro games now use the method from the Linux version too, the same as in PS5 games.
- **The frame rate test is Abyssal Garden**, the world under water from VeyAmux for Linux. It flies by itself, or swim with the sticks and L2/R2. Its world is built the first time you open it, which takes a while.
- **The Code theme's music** is only its drums and a dark atmosphere now; the synthesizer that took over is gone.
- **The installer works with NanoDNS** and brings its own HTTPS. Send `VeyAmux-Installer.elf` to port 9021 to install or update; your settings, games and saves stay.
- **The buttons' symbols** (cross, circle, square, triangle) sit in the middle of their buttons, and every icon is centred.
- **Text on the front page** no longer leaves a single word on the last line. *Language* has a globe.
- **Test: frame generation in PS5 games**, with VeyAmux's own method from the Linux version. Pick a game under *Games* and set *Frame generation* before it starts; the choice is kept for each game. It needs a 120 Hz screen and a game with two uncompressed screen buffers of up to 4K; the first is MARVEL Tōkon: Fighting Souls. VeyAmux checks its own picture against the game's before it shows any, and stops by itself if the game gets slower. In every other game it goes on without added pictures. Save first: the game or the console can crash. Without it, VeyAmux does not touch the game.

Most cores and the base PS5 have not been tried on a console yet. If something fails, please send `/data/veyamux/veyamux.log`.
No games, BIOS files, firmware or keys are included. Not made or endorsed by Sony Interactive Entertainment.
