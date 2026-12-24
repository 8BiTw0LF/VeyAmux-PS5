# VeyAmux PS5: plan og viden

Status 24. december 2026: 0.2 er bygget til PS5, men har ikke kørt på en konsol endnu.

## Trin
1. **Programmet starter på konsollen** (Pro og almindelig): billede i 4K, 60/120 Hz, controller, musik, temaer. *Klar til test.*
2. **Demoen:** MihawkGen i 4K, 30, 40 og 60 fps. Mål tiden pr. billede på begge modeller (tallet står øverst til højre). *Klar til test.*
3. **Spil:** hjælperen finder spillene, og det valgte starter. *Klar til test; stierne til navne og billeder er ikke bekræftet på en konsol.*
4. **Kun kigge:** hjælperen måler et rigtigt spils billedskift (hvor ofte, hvilke buffere, hvilket format) uden at ændre noget.
5. **Et ekstra billede i ét spil,** offline: først en ren kopi af det forrige billede for at få takten på plads, så MihawkGen.
6. **Flere spil,** en profil pr. spil, og valget i VeyAmux' launcher.
7. **Emulatorer** (se nedenfor).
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
- Ikke med endnu. VeyAmux til Linux har libretro-delen, men kerner til Linux kan ikke køre på PS5: hver kerne skal bygges til den.
- PS5_RetroArch (Mihawk) viser, at det kan lade sig gøre, med 33 kerner. Nogle tegner med Vulkan, resten på processoren.
- Første skridt: libretro-delen fra VeyAmux til Linux og en enkel kerne (fx NES) gennem VeyAmux' billede, lyd og controller.
- Kerner med ikke-kommerciel licens (fx Snes9x, Genesis Plus GX, FBNeo) må ikke følge med. BIOS og spil følger aldrig med.

## Faste regler
- Intet arbejde med selve jailbreaket, ingen spilkopier, ingen firmware eller nøgler i projektet.
- Kun offline. Ingen ændringer i onlinespil.
- Ændringer i et spil skrives kun, når de oprindelige bytes passer, og aldrig til spillets filer.
- Lossless Scalings filer deles ikke.
