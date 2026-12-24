# VeyAmux PS5: plan og viden

Status 24. december 2026: 0.3 er bygget til PS5, men har ikke kørt på en konsol endnu.

## Trin
1. **Programmet starter på konsollen** (Pro og almindelig): billede i 4K, 60/120 Hz, controller, musik, temaer. *Klar til test.*
2. **Demoen:** MihawkGen i 4K, 30, 40 og 60 fps. Mål tiden pr. billede på begge modeller (tallet står øverst til højre). *Klar til test.*
3. **Spil:** hjælperen finder spillene, og det valgte starter. *Klar til test; stierne til navne og billeder er ikke bekræftet på en konsol.*
4. **Kun kigge:** hjælperen måler et rigtigt spils billedskift (hvor ofte, hvilke buffere, hvilket format) uden at ændre noget.
5. **Et ekstra billede i ét spil,** offline: først en ren kopi af det forrige billede for at få takten på plads, så MihawkGen.
6. **Flere spil,** en profil pr. spil, og valget i VeyAmux' launcher.
7. **Emulatorer:** 47 kerner er med fra 0.3 (se nedenfor). *Klar til test.*
8. Senere: Retro TV, opskalering, medier, Moonlight.

## Hvorfor ikke et gennemsigtigt vindue
Et vindue ovenpå kan hverken læse spillets billeder eller bestemme, hvornår de vises. Frame generation skal ind, hvor spillet
afleverer sit billede.

## Hvad andre har fundet ud af (åben kildekode, GPL-3.0/MIT)
- **ps5-lsfg (Zcc09), FW 7.40:** spil viser billeder gennem `sceVideoOutSubmitEopFlip`, ikke `SubmitFlip`. Bufferne ses i
  `sceVideoOutRegisterBuffers2`, når spillet starter. De er flisede (tiled), ikke linjevis.
- **ps5-mvfg (hbashton):** kører på Pro og almindelig PS5, testet i ét spil. Bundet til spillet: krogenes adresser og
  bevægelsesdata. Ikke bundet: Vulkan-driveren, takten og visningen. Der registreres 4 ekstra skærmbuffere.
- **LPZ Framegen (Lilpez):** også ét spil; bruger MihawkGen, Lossless Scaling eller spillets egne bevægelsesdata.
- VeyAmux' metode bruger kun billederne, så den behøver kun billedskiftet, ikke spillets bevægelsesdata.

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
- **Næste:** kerner, der tegner 3D med grafikchippen (N64, Dreamcast, PSP). De skal tegne i VeyAmux' egen Vulkan.

## Faste regler
- Intet arbejde med selve jailbreaket, ingen spilkopier, ingen firmware eller nøgler i projektet.
- Kun offline. Ingen ændringer i onlinespil.
- Ændringer i et spil skrives kun, når de oprindelige bytes passer, og aldrig til spillets filer.
- Lossless Scalings filer deles ikke.
