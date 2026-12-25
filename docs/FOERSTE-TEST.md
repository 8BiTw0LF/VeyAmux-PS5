# Første test på konsollen

## Læg det ind
**Nemmest:** send `VeyAmux-Installer.elf` til ELF-loaderen på port 9021. Den henter selv den nyeste udgivelse fra GitHub. Uden net: læg
`VeyAmux-PS5-0.3.1.zip` (uden at pakke den ud) på et USB-drev i konsollen først. Beskeder på skærmen fortæller, hvordan det går. Send den igen, når der er en nyere pakke; dine indstillinger
og spil bliver. Virker den ikke, så hent `/data/veyamux/installer.log`, og gør det i hånden:

1. Pak ZIP-filen ud, og læg mappen `PPSA99271` i `/data/homebrew/` på konsollen (FTP eller USB).
2. ELF-loaderen (port 9021), kstuff og ShadowMountPlus skal køre. På firmware 14.00-14.42: ShadowMountPlus **1.7beta13 eller nyere**, og en
   kstuff, der er lavet til netop din firmware. Start VeyAmux fra startskærmen.

## Prøv i denne rækkefølge, og notér, hvor det stopper
1. **Startsiden:** kommer den frem? Er bevægelsen glidende? L1/R1 skifter tema; fortsætter musikken samme sted i den nye stil?
2. **Retro-spil → Mr. Boom** (kræver ingen filer). Det er den vigtigste test: virker billede, lyd og controller? Hold touchpad'en
   nede for menuen, gem, gå tilbage til det gemte, prøv *Billede: Gammelt tv*, og afslut. Åbn det igen: fortsætter det?
3. **Dine egne spil:** åbn *Retro-spil* én gang, så laver VeyAmux mapperne i `/data/veyamux`. Læg spil i `games/<system>/` og BIOS i
   `bios/`. Siden viser den præcise mappe og de filnavne, der mangler. Prøv gerne ét spil fra hvert system, du har.
   Tag **N64, Dreamcast og PSP til sidst**: de tegner med grafikchippen på en ny måde. Er et spil ikke glidende, så skriv hvilket.
4. **Din egen kerne:** læg en `NAVN_libretro.so`, bygget til PS5, i `/data/veyamux/cores` (se CORES.md).
5. **120 Hz:** sæt konsollen til 120 Hz, og prøv *40 → 120 fps* på forsiden og *Frame generation* i et retro-spils menu.
   Hvad står der ved "pr. genereret billede" (ms)?
6. **Spil:** kommer listen over installerede spil? Er navne og billeder rigtige? Starter et af dem?
7. **Touchpad i PS5-spil:** slå *Indstillinger → Test af touchpad i PS5-spil* til, start et spil fra *Spil*, og hold touchpad'en nede i 3
   sekunder. Kommer der en besked? Virker controlleren stadig i spillet? Send `/data/veyamux/games.log`. Menuen selv er ikke lavet endnu.
8. **Indstillinger → Afslut VeyAmux:** kommer du pænt tilbage til startskærmen?

## Går noget galt
Hent **`/data/veyamux/veyamux.log`** (eller `/data/homebrew/PPSA99271/veyamux/veyamux.log`), og tag et billede af skærmen. Den sidste
linje viser, hvor langt VeyAmux kom. Har du startet VeyAmux igen, ligger den forrige log ved siden af som `veyamux.log.old`.

Hold konsollen offline imens.
