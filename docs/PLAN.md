# VeyAmux PS5: plan og viden

Status 25. december 2026: VeyAmux kører på en PS5 Pro (14.42): menuen, billedet og Mr. Boom er bekræftet.

## Trin
1. **Programmet starter på konsollen** (Pro og almindelig): billede i 4K, 60/120 Hz, controller, musik, temaer. *Klar til test.*
2. **Demoen:** MihawkGen i 4K, 30, 40 og 60 fps. Mål tiden pr. billede på begge modeller (tallet står øverst til højre). *Klar til test.*
3. **Spil:** hjælperen finder spillene, og det valgte starter. *Klar til test; stierne til navne og billeder er ikke bekræftet på en konsol.*
3b. **VeyAmux' menu i PS5-spil** (touchpad'en holdt i 3 sekunder, som i retro-spil):
   - En payload for sig selv får ikke lov til at læse controlleren, mens et spil har den (`scePadOpen`: 0x809b0081, målt på 14.42 den 25. december 2026).
   - Hjælperen starter derfor en lille tråd i konsollens egen brugerflade, SceShellUI, som læser den (`helper/inside.c`). Metoden er fra ps5-dualsense-overlay og Common FPS. *Klar til test på 14.42.*
   - **At tegne menuen i konsollens brugerflade er opgivet** (26. december 2026): på 14.42 blev teksten lagt ind, men spillet lukkede ned.
   - **Menuen tegnes i stedet ved spillets eget billedskift**, samme sted som frame generation. FGNG (Swordpdf, GPL-3.0) gør det i GTA VI ved
     at skifte én pegepind i spillets importtabel, `sceAgcDcbSetFlip`. FGNG's adresser gælder kun GTA VI i én version. VeyAmux finder selv
     pegepinden ud fra funktionens navn i kernens tabeller (`helper/imports.c`), så den ikke kender noget spil på forhånd.
   - *Bekræftet på 14.42 (27. december):* pegepinden blev fundet i alle fire PS5-spil: GTA VI, Phantom Blade Zero, Marvel's Wolverine og
     ACE COMBAT 8. Alle bruger `sceAgcDcbSetFlip` og `sceVideoOutRegisterBuffers2` direkte fra spillet. PS4-spillet The Order: 1886 bruger
     `sceVideoOutSubmitFlip` og `sceGnmSubmitAndFlipCommandBuffers`; PS4-spil skal derfor have deres egen krog.
   - *Klar til test:* krogen og det tomme vindue (`helper/hook.c`). Hjælperen går ind, mens spillet starter, og noterer skærmbufferne.
     Touchpad'en holdt i 3 sekunder viser eller skjuler vinduet. Det fyldes med GPU'ens egen fyld-kommando i hele felter på 128 x 128 punkter.
     Prøvet på pc mod en efterlignet GPU, ikke på konsol. Ukendt: om spil med komprimerede skærmbuffere (DCC) viser vinduet rent.
   - Mangler derefter: tekst og styring, og at spillet ikke mærker knapperne, mens menuen er åben.
4. **Kun kigge:** hjælperen måler et rigtigt spils billedskift (hvor ofte, hvilke buffere, hvilket format) uden at ændre noget.
5. **Et ekstra billede i ét spil,** offline: først en ren kopi af det forrige billede for at få takten på plads, så MihawkGen. Takten fra XRS Sync (se nedenfor).
6. **Flere spil,** en profil pr. spil, og valget i VeyAmux' launcher.
7. **Emulatorer:** 48 kerner er med, også N64, Dreamcast og PSP (se nedenfor). *Klar til test.*
8. Senere: Retro TV, opskalering, medier, Moonlight.

## Hvorfor ikke et gennemsigtigt vindue
Et vindue ovenpå kan hverken læse spillets billeder eller bestemme, hvornår de vises. Frame generation skal ind, hvor spillet
afleverer sit billede.

## Hvad andre har fundet ud af (åben kildekode, GPL-3.0/MIT)
- **ps5-lsfg (Zcc09), FW 7.40:** spil viser billeder gennem `sceVideoOutSubmitEopFlip`, ikke `SubmitFlip`. Bufferne ses i
  `sceVideoOutRegisterBuffers2`, når spillet starter. De er flisede (tiled), ikke linjevis.
- **ps5-mvfg (hbashton):** kører på Pro og almindelig PS5, testet i ét spil. Bundet til spillet: krogenes adresser og
  bevægelsesdata. Ikke bundet: Vulkan-driveren, takten og visningen. Der registreres 4 ekstra skærmbuffere.
- **LPZ Framegen (Lilpez):** også ét spil, kun almindelig PS5; se nedenfor.
- VeyAmux' metode bruger kun billederne, så den behøver kun billedskiftet, ikke spillets bevægelsesdata.

## LPZ Framegen 2.0 og XRS (gennemgået 24. december 2026, GPL-3.0)
- **XRS** (selve metoden) bygger på spillets bevægelsesvektorer, dybde, HUD-lag og kamera. Adresserne er fundet i ét bestemt spil.
  Den kan ikke bruges på et færdigt billede, altså hverken på Linux-udgavens kilder eller på retro-spil, der tegnes af processoren.
  Først relevant i trin 6, i en profil til et spil, hvor de data er fundet. MihawkGen har allerede en lignende vej (`fg_splat`).
- **XRS Sync** (takten) er uafhængig af spillet: mellembilledet laves, i samme øjeblik det nye rigtige billede er der, og vises først.
  Ved 2× er forsinkelsen et halvt billede i stedet for et helt. Retro-spillene og Linux-udgaven gjorde det allerede; demoen gør det nu
  (`app/pacing.h`). **Brug den takt i trin 5.**
- **Kameraklip:** intet mellembillede mellem to scener. `app/cut.h` til retro-spil; på Linux `LxInterp.hlsl`.
- **Til trin 4 og 5:**
  - Hukommelse på grafikchippen: MihawkGen med Guard bruger 58 MiB, XRS 94 MiB. Det er tæt på det, et stort spil efterlader (se nedenfor).
  - En port på grafikchippen måler før hvert mellembillede, om det når skærmens næste opdatering. Ellers springes det over.
  - Spillet beder selv om 30 Hz i menuer og film (`sceVideoOutSetFlipRate`). Det skal holdes på 60, ellers falder takten.
  - Et billedskift uden vsync giver revner; det skal laves om til vsync.
  - Skifter spillet skærmbuffere eller mellem SDR og HDR, skal genereringen stoppe.
  - **Hviletilstand:** konsollen varsler ca. 130 ms før, den fryser spillet. Intet eget arbejde må ligge på grafikchippen da. Varslet læses
    forskelligt på forskellige firmwares, så det må kun bruges, når konsollen først er set vågen.
  - Når spillet lukker, røres det ikke mere, før det er helt væk (ellers kernel panic).
  - FW 9.60: genererede billeder nåede ikke skærmen; uløst hos dem.

## Almindelig PS5 og Pro
- **Hukommelsen er den største forskel:** ca. 12,1 GB til spil på den almindelige og 13,3 GB på Pro. Et stort spil kan efterlade
  under 100 MB på en almindelig PS5. Det skal måles pr. spil, før noget lægges ved siden af det.
- Mihawk måler 2,2 ms pr. 4K-billede på en almindelig PS5. Alt vurderes derfor på den, ikke på Pro.
- Programmet bruger ingen Pro-funktioner og kræver ingen bestemt firmware (`requiredSystemSoftwareVersion` 0).

## Firmware
- Titlen kalder ikke kernen. Hjælperen bygges med ps5-payload-dev/sdk fra 23. december 2026 (dfcd88c), det første med 14.40/14.42.
- Bygges hjælperen med et ældre SDK, stopper den straks på 14.42.

## Emulatorer (libretro)
- **Med fra 0.3.** VeyAmux indlæser selv kernerne (`app/core/`, efter PS5_RetroArch) og viser dem gennem sit eget billede, sin lyd og
  controllerne: `app/retro.cpp`. Mapper, systemer og BIOS: `app/library.cpp`. Til brugerne: [CORES.md](CORES.md).
- Kerner bygges med `cores/build.sh` efter `cores/list.txt`, der låser hver enkelt til en bestemt udgave af kildekoden.
- `tests/cores.sh` kører de **færdige PS5-kerner** på en pc gennem VeyAmux' egen indlæser med små testspil, vi selv har lavet. Det viser
  ikke konsollens egne regler for hukommelse og dens fart.
- Kerner med ikke-kommerciel licens (Snes9x, Genesis Plus GX, PicoDrive, FBNeo, Opera) følger ikke med; folk kan selv lægge dem ind.
- **3D-kerner (24. december 2026):** Mupen64Plus-Next, Flycast og PPSSPP i Mihawks PS5-udgaver. `app/core3d.cpp` giver hver kerne sin
  egen Vulkan-enhed (PS5-driveren deler selv køen mellem enheder), og `core3d.comp` læser det færdige billede ind i hukommelsen.
  Alt andet er derfor uændret: gemte spil, gammelt tv, sceneskift og frame generation.
  - Afprøvet på pc med PS5-kernerne og egne testprogrammer. **Farten på konsollen er ukendt.** Er den for lav, er første skridt mindre
    opløsning, næste at bruge kernens billede direkte uden om hukommelsen.
  - Dreamcast: konsollens `shm_open` virker kun uden navn, så Flycast tager sin langsommere hukommelsesvej, som i PS5_RetroArch. Kan
    gøres hurtigere, når den først kører.
  - Angrylion (N64) er bygget fra, fordi licensen ikke er afklaret.

## Faste regler
- Intet arbejde med selve jailbreaket, ingen spilkopier, ingen firmware eller nøgler i projektet.
- Kun offline. Ingen ændringer i onlinespil.
- Ændringer i et spil skrives kun, når de oprindelige bytes passer, og aldrig til spillets filer.
- Lossless Scalings filer deles ikke.
