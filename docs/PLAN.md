# VeyAmux PS5: plan og viden

Status 25. december 2026: VeyAmux kører på en PS5 Pro (14.42): menuen, billedet og Mr. Boom er bekræftet.

## Trin
1. **Programmet starter på konsollen** (Pro og almindelig): billede i 4K, 60/120 Hz, controller, musik, temaer. *Klar til test.*
2. **Demoen:** Abyssal Garden fra Linux-udgaven (`app/abyssal`, brugerens ønske 27. december 2026), 1080p forstørret til 4K, med VeyAmux' egen metode ved 30, 40 og 60 fps.
   Scenens egen kode kører på et lille WebGPU-lag over titlens Vulkan (`webgpu_vk.cpp`); shaderne er lavet på forhånd (`tools/abyssal.sh`). På pc er
   billedet pixel for pixel Linux-udgavens (`tests/abyssal.sh`). Verdenen bygges én gang, ca. 15-20 s. Farten på konsollen er ukendt. Mål tiden pr. billede på begge modeller (tallet står øverst til højre). *Klar til test.*
3. **Spil:** hjælperen finder spillene, og det valgte starter. *Klar til test; stierne til navne og billeder er ikke bekræftet på en konsol.*
3a. **Remote Play og Streaming** (27. december 2026) på forsiden i stedet for frame generation og indstillinger (de er på Options-knappen). `app/services.cpp`
   finder konsollens apps og åbner dem. **Brugerens valg (27. december 2026, 03:32):** Remote Play = Xbox Cloud, GeForce NOW og Moonlight (ingen
   PlayStation Remote Play: vi er allerede på en PlayStation). Streaming = Jellyfin, Plex og YouTube som [TizenTube](https://github.com/reisxd/TizenTube).
   Tjenester med DRM er droppet. **Vores egen frame generation skal virke på tværs af alle funktioner.**
   - Målet er, at de kører i VeyAmux selv, så tæt på Linux-udgaven som muligt. Rækkefølge: Jellyfin og Plex, Moonlight, Xbox Cloud (koden fra PSBox, GPL-3.0),
     GeForce NOW (OpenNOW PS5, GPL-3.0), til sidst YouTube.
   - PS5-browserne (ProsperoWeb, BrowserPS5) har ingen WebRTC, så Xbox Cloud og GeForce NOW skal have egne klienter.
   - **YouTube er bygget (27. december 2026), ikke prøvet på konsollen eller mod det rigtige YouTube** (herfra er der ingen adgang). `app/tube/`:
     - Ingen browser: VeyAmux spørger YouTube som et tv (`tube.cpp`), på samme måde som PStube, der virker på en PS5 Pro i december 2026. TizenTube er et
       script til en browser; dets funktioner er lavet efter her: ingen reklamer, SponsorBlock, DeArrow, hastighed, kø, skjul Shorts og det sete.
     - Fem klienter prøves i rækkefølge (tabellen er SmartTubes). Hele filer foretrækkes; ellers stykvis (`sabr.cpp`). Live er HLS (`media/hls.cpp`).
     - **YouTube kan svare ja til få bytes og nej (403) til resten** (set på konsollen 27. december kl. 22:46). Derfor hentes 512 KB og et stykke midtvejs, før en
       vej vælges, filer hentes i stykker fra 512 KB til 4 MB, en vej, der afvises, prøves ikke igen de næste 10 minutter, og til sidst bruges HLS som ved live. Af alle klienters HLS-lister bruges den
       fineste (loggen: `tube: in parts, as ... up to ... lines`). Siger SABR "bevis kommer snart" (58: 2), bruges den, så længe den kommer, hvis den er finere.
     - Billede og lyd er to strømme (`Player`, `Reel`); hastighed uden ændret tonehøjde er `media/stretch.h`.
     - Login med en kode som på et tv. Nøglen ligger i `/data/veyamux/youtube/account.json` (kun læsbar for VeyAmux).
     - Virker det ikke længere, er det oftest YouTube, der har ændret sig: loggen siger `tube: as <klient>: ...`. Se efter nye tabeller i SmartTube og PStube.
     - Mangler: kommentarer, HDR ud til skærmen, Shorts som egen visning, premiere-chat.
     - Prøver: `tests/tube_test.cpp` mod `tests/tube/server.py`, der sender rigtige videoer på alle tre måder.
   - **Netværk (rettet 27. december 2026):** alle forespørgsler fra titlen fejlede på konsollen med "Unsupported protocol". curl gjorde stikforbindelser
     ikke-ventende med `fcntl`, som en titel ikke må; `installer/net.sh` retter det til `SO_NBIO`. `tests/title_net.c` laver titlens regler på en pc.
   - **Jellyfin og Plex er bygget (27. december 2026), ikke prøvet på konsollen.** `app/media/`: `net` (curl og Mbed TLS), `library` (samme kald som Linux'
     `MediaLibrary.cpp`), `player` (FFmpeg 7.1.6 og dav1d; lyden er uret), `film` (farver, HDR til SDR, og `Between` mellem filmens billeder), `pages`.
     - Kun direkte afspilning: serveren omregner ikke (HLS mangler). Billed-undertekster (PGS), HDR ud til skærmen og søgning mangler.
     - **FFmpeg har alt med** (27. december 2026): alle afkodere og filtyper, der ikke kræver andre biblioteker. Farver, som skærmkoden ikke tager (RGB, grå,
       pakket YUV), oversættes med swscale (`Plain` i `player.cpp`).
     - **VP9 får chippen ét billede ad gangen.** Med fire gav konsollen billeder bygget på de forkerte (PStube målte det i 4K). Det læste skal også ud af
       processorens cache før hvert kald (`past`).
     - **Live med lyden for sig:** lydlisten kan være ren AAC, hvor kun et ID3-mærke siger tiden (`Hls::unwrap`, `Player::shift_`).
     - **Hardware-afkodning** (`chip.cpp`, `sceVideodec2`): H.264, HEVC og VP9; chippen skriver direkte i Vulkans hukommelse. AV1 går på processoren.
       Siger chippen nej, fortsætter FFmpeg samme sted. Svarer den slet ikke, bruges den ikke igen, før VeyAmux genstartes. Loggen: `film: decoded by`.
     - **Lyden:** konsollen læser et stykke lyd, efter at kaldet er vendt tilbage, så `platform.c` skifter mellem fire buffere (én gav knas). Filmens lyd
       laves af sin egen tråd 32 ms forud (`Player::pump`); konsollens lydtråd venter aldrig på nogen. Loggen: `film: the sound ran dry`.
     - **Surround:** otte kanaler til konsollen (format 2; for, midte, bas, side, bag) eller virtuel surround til hovedtelefoner (`head.cpp`, KEMAR-målinger).
       Valget ligger i Indstillinger og på op/ned under filmen. Afviser konsollen otte kanaler, bliver det stereo. Loggen: `audio: 8 channels`.
     - Prøvet på pc med en opdigtet chip (`tests/videodec2_fake.cpp`), også når den fejler eller hænger. **Ikke prøvet på konsollen.**
     - En titels stikforbindelser kan kun gøres ikke-blokerende med `SO_NBIO` (0x1200). `umask`, `pipe2` og `if_nametoindex` findes ikke i en titel.
     - Nøglerne ligger i `/data/veyamux/media/servers.json` (kun læsbar for VeyAmux), aldrig i adresser eller log.
     - Usikkert på konsollen: om søgningen på netværket (UDP 7359) er tilladt, om skærmen dæmpes under en film, og farten.
     - Prøver: `tests/library_test.cpp` mod `tests/media_server.py`, `tests/player_test.cpp` med film fra `tests/films.py`.
   - **Mediecenteret bygges efter [PM4K-TV](https://github.com/8BiTw0LF/PM4K-TV)** (brugerens ønske 27. december 2026). PM4K er Python inde i Kodi. Kodi
     findes ikke til en PS5-titel (vindue, OpenGL og Python mangler), og afkodningen er den samme FFmpeg. Funktionerne laves derfor i VeyAmux selv
     (GPL-2.0-or-later passer med vores GPL-3.0). Rækkefølge:
     1. Undertekster: ASS med udseende (libass), billeder (PGS, VobSub, DVB), automatisk sprog som `pm4ktv_subtitles.py`, og løft over menuen.
     2. Bibliotek: søgning, samlinger, medvirkende, lignende, afspilningslister, set/ikke set, flere versioner af samme film.
     3. Afspilning: egne mapper og USB, kapitler, billedhastighed som filmen (24 Hz), HDR10 ud til skærmen, omregning på serveren som sidste udvej.
     4. Dolby Vision: profil 7 og 8 vises som deres HDR10-lag; profil 5 kræver omregning af farverne (libplacebo/libdovi). Lyd som bitstrøm (Atmos, DTS:X)
        er ikke undersøgt; vi sender 7.1 som PCM.
   - **Moonlight er bygget (27. december 2026), ikke prøvet på konsollen.** `app/live/`:
     - `live`: det fælles for alt, der spilles et andet sted: tager hele billeder og Opus-pakker imod, afkoder (chippen ét billede ad gangen for lav
       forsinkelse, ellers FFmpeg), og viser med billeder imellem. **Xbox Cloud og GeForce NOW skal bruge den samme.**
     - `moonlight`: finder pc'er (mDNS), vækker, parrer (fire tal), spilliste, start og selve strømmen med moonlight-common-c. Pc'en kendes kun på sit
       certifikat. Nøgler: `/data/veyamux/moonlight/pcs.json` (kun læsbar for VeyAmux).
     - `triggers`: de adaptive triggere, efter ProsperoLight. `pages`: siderne og menuen i spillet (hold touchpad'en nede; med L3 Select, med R3 Guide).
     - En titel har ingen `getaddrinfo` og `pthread_setname_np`; rettelserne ligger bag `VEY_PS5` i biblioteket.
     - Mangler: HDR, mus og tastatur, touchpad som flade, bevægelse, mikrofon. AV1 bruges ikke (chippen kan det ikke).
     - Prøvet fra ende til anden mod en opdigtet pc, der virkelig streamer (`tests/live_test.cpp`, `tests/live/`), med tabte billeder og en chip, der fejler
       eller hænger. En rigtig Sunshine har ikke været prøvet. Loggen: `moonlight:` og `live:`.
   - **`app/between`** er den fælles vej: den kører listen af trin fra `framegen/veyamux/plan.c` i titlens Vulkan, på to billeder i enhver størrelse fra
     512 x 384. Testen og retro-spillene bruger den nu; video og streams skal også. **Film og streams** får fra 28. december MihawkGens netværk ved siden af, som Linux
     har haft som standard siden 2.5.1, og en vagt (`doubt.hlsl`, `guard.hlsl`): hvor ingen bevægelse passer, bliver filmens eget billede stående, så der ikke
     kommer ghosting. `tools/film-quality.sh` måler den. Først dæmpes flimmer (`calm.hlsl`, Linux'
     LxDeflicker), og takten er jævn (`Player::pace`): tider afrundet til millisekunder rettes, og hvert billede står lige mange opdateringer. Målt på
     PS5 Pro: 4,3-4,7 ms i 4K, 3,1 i 1440p, 2,3 i 1080p. Er den for dyr på konsollen, slår den netværket fra selv (loggen: `film: ... ms for each added picture`).
     Til retro-spil og testen er MihawkGen ikke med: på samme klip i 720p gav den 33,02 dB mod
     34,94 dB for vores egen. På tegnet pixelgrafik (256 x 224 forstørret 4 gange) giver vores 35,1 dB. Farten på konsollen er ikke målt.
3b. **Frame generation vælges i spillisten**, før spillet starter (27. december 2026). Der er ingen menu i selve spillet: et vindue ovenpå kan
   ikke lave billeder, og menuen krævede kode i konsollens brugerflade. Den kode er fjernet. Valget huskes for hvert spil.
   - Uden valget rører VeyAmux ikke spillet. PS4-spil kan få CRT (3c), frame generation og SGSR 1.
3c. **CRT-look eller frame generation, aldrig begge** (28. december 2026). De fem fra Linux (`framegen/crt`, `app/crt.*`) til retro-spil, Abyssal Garden og PS5-spil.
   - *PS5-spil:* samme krog som frame generation (`helper/hook.c`, `crt`), men enklere: lige før spillets billede vises, gøres det lille (480 linjer, `shrink`) og
     tegnes igen i spillets egen buffer. Ingen ekstra billeder, ingen 120 Hz, 1-6 buffere, 2,75 MiB hukommelse. Først kun det lille billede, som ingen ser; det
     sammenlignes med spillets 32 steder (`director.c`, `alike`), og først derefter tegnes der. Over 5 ms tre gange i træk: det slår fra. **Ikke prøvet på en konsol.**
   - *Komprimerede buffere* (Silksong, `208`): afvises. Vejen er enten at læse med `meta` og vise egne ukomprimerede buffere, eller at skrive råt og nulstille `meta`; begge skal måles.
   - *PS4-spil* (`old_*` i `hook.c`, `frames_crt_old` i `frames.c`): vores arbejde går ind som en ekstra kommandoliste lige før konsollens plads til billedskiftet (NOP `687507xx`,
     også når der står indstillinger bagefter). Fra VCFG (MIT): kommandoernes rækkefølge, T#/V#/S# og Pro-bitten; fra OpenGNM (MIT): hvordan billedet ligger (kontrolleret mod dens
     kode for alle felter i fire størrelser). Shaderne er de samme, oversat til GFX7 (`built/ps4`, `tools/ps4-shaders.patch`). `tests/gcn.h` kører dem for alvor: højst 0,4 af 255 fra
     Vulkan i snit. Om billedet ligger som på PS4 eller PS4 Pro, spørges konsollen om, og billedet selv skal sige det samme. Først usynligt, så sammenlignet, så vist. **Ikke prøvet på en konsol.**
   - Spil, der selv beder om billedet med `sceVideoOutSubmitFlip` (The Order: 1886), får vores arbejde som en liste for sig (hjælper 0.38).
3d. **Én indgang til alle PS5-spil** (28. december 2026). Krogen leder nu både efter funktionerne og efter plads i spillets egne moduler (`imports_own`, `struct hook_place`), ikke kun i
   `eboot.bin`. GTA VI's egen kode kan ikke læses, men dens `libc.prx` og lignende kan muligvis (ViceTuner bruger den plads på 14.42). Sidetabellerne røres ikke (`HOOK_BY_TABLES` = 0). **Ikke
   prøvet på en konsol.** Hvert modul, plads og grund står i loggen (`fg:`). Tilbage: spil der viser billedet fra processoren.
4. **Ind i spillet** (`helper/hook.c`, `imports.c`, `room.c`). Krogen går ind og måler; billederne er trin 5.
   - Bekræftet på 14.42: GTA VI, Phantom Blade Zero, Marvel's Wolverine og ACE COMBAT 8 bruger alle `sceAgcDcbSetFlip` og
     `sceVideoOutRegisterBuffers2` direkte fra spillet. VeyAmux finder dem ud fra navnet. PS4-spil (The Order: 1886) bruger
     `sceVideoOutSubmitFlip`/`sceGnm...` og skal have deres egen krog.
   - **Brug aldrig ptrace på et spil.** Første forsøg lånte en af spillets tråde for at skaffe hukommelse, og GTA VI kom aldrig videre end
     opstarten. Leonida (lowbit) har målt det samme. Nu holdes spillet med SIGSTOP, og koden (under 500 bytes) ligger i den ubrugte rest af
     den sidste side bag spillets egen kode. Stedet regnes ud fra hovedet i spillets `eboot.bin`.
   - *Bekræftet på 14.42 (27. december):* i Hollow Knight: Silksong gik krogen ind, og spillet kørte 177 s med ca. 117 billeder i sekundet:
     3 buffere, 3840 x 2160, format `8000000022000000`, **komprimerede (`208`)**.
   - *Bekræftet (27. december):* MARVEL Tōkon: Fighting Souls kørte 116 s med krogen: 2 buffere i 4K, format `8100000022000000`, **ikke
     komprimerede**, ca. 56 billeder i sekundet, 230 MiB fri ved start. Det er det bedste spil at bygge trin 5 på.
   - **GTA VI, årsagen fundet (27. december):** pladsen er der, men konsollens normale læsning får intet ud af GTA VI's kode, heller ikke efter
     20 s, og svarer alligevel ja. FGNG og Leonida går derfor via sidetabellerne. **Vores forsøg på det (`helper/raw.c`, hjælperen 0.10) gav
     kernel panic på brugerens konsol.** Årsagen er ukendt, og vejen er slået fra (`HOOK_BY_TABLES`), til den er fundet. GTA VI røres ikke.
   - **Mulige årsager til vores kernel panic, set i [ps5debug-NG](https://github.com/Pharaoh2k/ps5debug-NG) (27. december 2026, GPL-3.0, kører på 14.42):**
     (1) fra firmware 14.00 ligger der en side af kernens egen kode i hvert program (`sigtramp_alias`, 0x800000000); læses den som data, genstarter
     konsollen straks. (2) Den finder tabellernes plads ved at prøve på sig selv med en kendt værdi; `raw.c` stolede på SDK'ets tal uden prøve. (3) Den
     afviser fysiske adresser over 64 GiB; vi tillod 1 TiB. Før `HOOK_BY_TABLES` slås til igen, skal alle tre med. Ikke bevist, hvilken det var.
     Brugeren har ps5debug-NG og kan læse data ud med den; dens *attach* bruger ptrace og må ikke bruges på et spil.
   - Krogen søger et frit stykke midt i pladsen, så andre værktøjer kan bruges samtidig; testen lægger alle Leonidas stykker ind.
   - Loggen (`fg:`) viser trin, buffere, format, komprimering, billeder pr. sekund og ledig grafikhukommelse. Det skal bruges til trin 5.
5. **Et ekstra billede mellem to af spillets** (27. december 2026). *Bygget, ikke prøvet på en konsol endnu.* Først til MARVEL Tōkon, men intet er
   bundet til det: ethvert spil med to ukomprimerede skærmbuffere på op til 3840 x 2160 i format `80`/`81` får det.
   - **Metoden** er VeyAmux' egen fra Linux (variant 4). `framegen/veyamux/plan.c` er listen af trin; både konsollens kommandoer og prøven på pc
     laves af den. `tools/fg-quality.sh` måler den: 35,66 dB mod 35,67 dB i Linux-udgaven på samme 4K-klip (Abyssal Garden, opskaleret fra 720p).
   - **`helper/frames.c`** laver listen om til grafikchippens kommandoer (ordene er FGNG's, `helper/fgng/`). Ca. 2000 ord pr. billede.
   - **`helper/hook.c`** (i spillet, 2,2 KB) tager 92 MiB ved første registrering, hvis spillet derefter har mindst 96 MiB tilbage, sætter to
     billeder bag spillets og beder om 120 Hz. Derefter gør den kun, hvad der bliver bedt om, ét lille skridt pr. billede.
   - **`helper/director.c`** (uden for spillet) bestemmer: 8 eller 10 bit, send arbejdet og læs det tilbage, 120 billeder uden at vise dem,
     sammenlign med spillets eget billede, vis, og hold øje med farten. Alt andet end det ventede ender med, at spillet kører uden.
   - **Målt i MARVEL Tōkon på PS5 Pro 14.42 (27. december 2026):** hukommelsen blev givet, 121 billeder lavet uden at vise dem, 1,80 ms hver, spillet
     holdt 57,8 billeder i sekundet. Så stoppede det: `sceVideoOutConfigureOutput(15)` svarede `0x80290016`. Mihawk har målt, at konsollen kun giver
     120 Hz til en titel, hvis `param.json` har `attribute3` med `0x80040`. Hjælperen (0.14) læser det for alle spil, og valget er lukket for
     spil, der siger nej. **Næste skridt:** 30 til 60 billeder på 60 Hz, som ikke kræver det, og et spil med 120 Hz og to ukomprimerede buffere.
   - **120 Hz og VRR til alle PS5-spil** (`helper/shell.c`, 28. december 2026). SceShellCore læser spillets beskrivelse ved start; bit `0x40` (120 Hz) og `0x40000` (VRR) i `attribute3`
     afgør det. Hjælperen leder det ene kald gennem 338 byte kode bag shellens egen, lægger de to bits til for netop det spil, der blev valgt, og sætter kaldet tilbage, når spillet er slut.
     Mønstrene er ps-patch-systems (prøvet af andre til 13.60; 12.00-mønstret bruges til 14.42). Stedet for bitsene tages ikke for givet: spillets tre attributter fra `param.json` skal stå der i
     rækkefølge. Kan koden ikke læses, får dens sider lov, så længe det varer (`kernel_mprotect`, som de andre værktøjer). Loggen: `120 Hz:`. **Ikke prøvet på en konsol.**
   - **2, 3 og 4 buffere, og 30 til 60** (samme dag). Lige så mange af vores som af spillets; med tre er der seks lister. Skærmen bedes først om 120 Hz, når der er noget at vise. `sceVideoOutSetFlipRate` og
     `sceVideoOutGetFlipStatus` går gennem krogen: spillets ønske om takt huskes, og det får aldrig vores billeder at se. Uden 120 Hz vises 30 som 60 på 60 Hz. Kan 40 billeder i sekundet vises jævnt? Ikke endnu.
   - **Komprimerede billeder** (Silksong, `208`; samme dag). Chippen læser dem med deres nøgler (ord 6 og 7 i billedets beskrivelse, som i GTA VI's egne ord hos FGNG). Ingen kan læse dem udefra, så
     `PEEK` lader chippen gøre billedet lille på fire måder (8 eller 10 bit, nøglerne lagt på to måder), og den glatte vinder; ellers røres intet. Vores egne billeder får nøgler, der alle er
     `ff` (ikke komprimeret). 
   - **Spil fra butikken på firmware 14** (28. december 2026, eftermiddag). Fra 14.42 er koden i alle PS5-spil fra butikken låst af hypervisoren: læses eller skrives den ved sin fysiske adresse, nulstilles
     konsollen med det samme (ps5debug-NG 1.3.5). SDK'ets `kernel_proc_copyout`/`copyin` gør netop det, når `mdbg` siger nej. Derfor går alt nu gennem `helper/careful.h`: først konsollens egen vej, og aldrig
     med magt, hvor der er kode. Er spillets kode låst, lægges vores bag en af de andre dele, og den side får lov at køre (`kernel_mprotect`, som Malice Menu gør i GTA VI fra butikken på 14.42).
     120 Hz-låsen åbner aldrig shellens sider på firmware 14; kan koden ikke læses, siger loggen det. **0.3.1-1798452565 har fejlen og må ikke bruges.**
   - **Set på konsollen 28. december 2026 (…65894):** vejen gennem data virker i GTA VI (kode låst, krogen inde efter 90 ms, 30 billeder i sekundet talt), men skærmen var sort: spillet blev holdt stille under
     opstart, og så fejler konsollens alderstjek (som Malice Menu beskriver). Nu holdes et spil aldrig stille. CRT-Geom blev vist i Tōkon, men i forkerte farver: spillet lader gennemsigtigheden stå
     med tilfældigt indhold, så 10 bit blev taget for 8. Nu afgør glatheden det. Silksong viste 1718 af vores billeder, men laver selv 120, så der var intet at vinde; det siges nu. CRT i spil med
     komprimerede billeder tegnes i vores egne, som vises i stedet. Hele hjælperens log kommer nu med i `veyamux.log`.
   - **Anden prøve samme aften (…77339):** CRT-Geom er rigtig i Tōkon (10 bit) og i Silksong (komprimeret). GTA VI er stadig sort, også uden at blive holdt stille. Forklaringen, der passer på tallene: spillet
     har 6388 MiB fri ved registreringen, tager selv 6236 MiB til sin pulje og meget af resten, og FGNG har målt cirka 1 MiB tilbage. Vores 2,75 MiB er for meget. CRT tager derfor sin hukommelse som
     "flexible" i spil med over 1 GiB fri ved registreringen. Frame generation skal bruge direkte hukommelse (64 MiB til skærmbilleder); ViceTuner og FGNG sænker puljen i spillets kode, og den er låst i
     butiksudgaven. Bliver et spil mørkt med frame generation, skrives det i `/data/veyamux/full_memory.txt` og startes uden næste gang.
   - **120 Hz på 14.40 til 14.42:** mønstret er kildahldevs (ps-patch-system #55, ét sted på en 14.42). Vores gamle mønstre fandt intet, men shellens kode kunne læses. Stedet for bitsene (0x214) kontrolleres stadig.
   - **Tredje prøve (…80268): frame generation virker på konsollen.** Tōkon: `attribute3 400000 became 440040, at word 21` (0x214 passer på 14.42), konsollen sagde ja til 120 Hz, 60 blev til 120 (301 af vores på
     fem sekunder, ingen udeladt). Phantom Blade Zero faldt til 15: det beder om sin takt ved hvert billede og nåede at sætte 3 mellem vores takt og vores første billede. Nu vises vores først, så dens ønske holdes
     tilbage. GTA VI med CRT nåede ikke ind, da konsollen endnu ikke svarede om siden; nu ventes der på det.
   - **Set på konsollen 28. december 2026 (…83591):** GTA VI kører med CRT-Geom i flexible memory; ACE COMBAT 8 60 → 120. Phantom Blade Zero faldt stadig til 15 med frame generation. Årsagen er genskabt i testspillet (`grid`): vores billede bar mærket (flipArg) fra billedet før, så spillet hørte først om sit eget, når vores var overstået, begyndte for sent og missede sin plads. Nu bærer vores spillets eget mærke, og `hook_status` siger, at billedet er vist, så snart vores er det; spillets forrige buffer er fri fra da af.
   - **2x, og 3x ved 40** (brugerens valg, 28. december 2026). Er der 64 MiB til overs, skrives to af vores billeder ind for hvert af spillets (`each`). Laver spillet 36-46 i tre sekunder, eller beder det selv om 40, vises begge (`three`, tiderne 1/3 og 2/3); efter 30 s, senere sjældnere, prøves det, om spillet kan mere.
   - **120 Hz og VRR uanset valg:** også med CRT og uden noget valgt (`HOOK_SCREEN`), når spillet startes fra VeyAmux. Medie-apps og PS4-spil er undtaget.
   - **Spil, der lukkede kort efter start (log 28. december 2026 kl. 21):** Hades, GTA III og begge Spider-Man lukkede efter 1-8 s. Vores kode lå i den del, der låses efter linkning (RELRO), og den gøres skrivebeskyttet under opstart, så den ikke længere må køre; `room_others` springer den nu over. Marvel's Wolverine lukkede begge gange, da arbejdet gik i gang, og Horizon gav ikke plads: spillets kommandoliste er sandsynligvis for kort til vores 1974 ord. Pladsen måles nu først (`left`, `few`), og der bedes aldrig om mere, end der er. Et spring (INDIRECT_BUFFER) til egne kommandoer er målt til at fryse konsollen (PS5_Vulkan, B8) og bruges ikke.
   - **Mangler stadig:** 007 First Light (64 bit pr. punkt), Kingdom Come (2 MiB fri ved start), Cyberpunk 2077 (billederne kan ikke læses fra processoren), GTA VI med frame generation.
   - **Set på konsollen 28. december 2026 kl. 22 (…90653):** Hades, Miles Morales og Wolverine lukker ikke mere; ACE COMBAT 8 fik 3x ved 40. Phantom Blade Zero blev stoppet af den nye måling af plads (0 ord fri).
   - **Regler for alle spil i stedet for enkelte (0.25):** (1) En kommandoliste med under 64 ord fri må vokse for spillets eget billedskift og spørges om mere; andre gør aldrig. (2) Er der ikke plads til hele blokken i de tredje 4 GiB, lægges kun dens begyndelse der ved at kortlægge den samme hukommelse to gange (`far`). (3) Billeder, som processoren ikke må læse, ser grafikchippen på, som ved komprimerede. (4) De fire kald, der sender kommandoer (`fn_sent`), tælles nu, til en egen afsendelse for spil med for kort liste (Wolverine: 116 ord fri).
   - **Fra Prism5 (HSgod/Prism5, GPL-3.0-or-later; læst 28. december 2026, commit fra 24. december):**
     - *Egen liste (0.26):* er spillets kommandoliste for kort, lægges vores arbejde og alle billedskift i en liste i vores blok (4 rum à 16 KiB), og den sendes lige efter spillets med det samme kald (`sent_list`, `sent_lists`; sidstnævntes argumenter er adresser, længder, antal). Først når 120 af spillets lister i træk er fundet (`row`). Kommer en liste ikke, sendes vores alligevel, og så er det slut (`missed`).
     - *Mindre hukommelse at tage af:* et spil, der ved registreringen har efterladt for lidt, noteres i `/data/veyamux/tight_memory.txt` og får næste gang 256 MiB mindre at vide (`cut`, sektionen `vey_more`). Det, der ikke kan være under stregen, får det hele alligevel. Viser spillet intet, noteres det med ` no`.
     - *Kan bruges, ikke lavet endnu:* skarphed og farver (RCAS, `opti_rcas.comp`), 64-bit-billeder (007). *Kræver spillets dybde og bevægelse:* FSR 3.1/FSR 4/PSSR-opskalering og MOTION; den del er bygget på deres egen Vulkan i spillet. *Bruges ikke:* vægte fra DLSS og Lossless Scaling.
     - Prism5 er selv kun prøvet til firmware 13.60.
   - **Set på konsollen 28. december 2026 kl. 23:50 (…98153):** Wolverine kører med egen liste (1381 lister, 0 udeladt, 3x ved 40). Phantom Blade Zero falder stadig til 15, også ved tempo 0. Kingdom Come fik lov til at gå over stregen tre gange. Hades har ingen plads i de tredje 4 GiB.
   - **0.27:** (1) `hook_status` trækker nu også vores billeder fra det samlede antal viste, og `sceVideoOutIsFlipPending` går gennem os (`hook_pending`); loggen siger, hvad spillet holder tid med. (2) Shaderne kan laves til en vilkårlig 4 GiB op til den 64. (`reach`, `put_code`): kun ét ord i koden siger hvilken, holdt op mod kompileringer til 2 og 3. (3) Et spil, der tog resten alligevel, holdes næste gang til stregen (`firm`).
   - **0.28, Lossless Scaling (LSFG):** brugerens egen pakke (`.ngp`, lavet på en pc af hans egen `Lossless.dll` med Swordpdfs bygger) læses fra `/data/veyamux/lossless`. `helper/lossless.c` lægger den ud én gang for hvert af spillets billeder, i samme form som vores egne programmer, så krogen kører den uden at kende forskel. Pakken er for stor til døren: hjælperen lægger den i spillets eget område, spillets tråd læser den (`sceKernelOpen/Read/Close`), og en kontrolsum sammenlignes (`DOOR_SUM`); ellers 1 KB pr. billede. Kommandoerne (op mod 22.000 ord i 4K) sendes i vores egen liste. Komprimerede billeder, anden størrelse eller for lidt hukommelse: vores egen frame generation. Prøvet på pc med en opdigtet pakke (`tests/pack.h`), aldrig med en rigtig, og ikke på konsollen endnu. Intet fra Lossless Scaling ligger i repoet.
   - **Set på konsollen 29. december 2026 kl. 02:55:** Lossless Scaling virker i Wolverine (egen liste, 22.053 ord, 3x ved 40). Hades virker med shaders i den fjerde 4 GiB, men kom sent i gang. Phantom Blade Zero falder stadig til 15. Kingdom Come gik ned, da det blev holdt til mindre hukommelse.
   - **0.29:** (1) *Phantom Blade Zero:* tallene passer med en skærm, der i virkeligheden står på 60 Hz: to billeder à to skærmbilleder er 15 i sekundet, og 30 uden vores. `sceVideoOutConfigureOutput` går nu gennem os (`hook_output`, idé fra Prism5), så spillet ikke kan sætte 120 Hz tilbage; sker det alligevel, bedes der om 120 igen, og hjælper det ikke to gange, regnes skærmen for 60 Hz (`back_at_60`). Loggen siger, hvor ofte skærmen tegnes. Samme fejl kunne halvere et spil uden frame generation. (2) *Hurtig start:* det, der blev fundet ud af om et spils billeder, huskes i `known_games.txt`, og arbejdet læses fra en fil: omkring 4 sekunder i stedet for 10 til 30. (3) *Hukommelse:* `firm` er væk. Et spil, der tager det hele, får ikke længere nej: vores tages først, fra enden, og spillet må få resten. Starter det ikke, røres det aldrig igen (` never`). (4) Prøven for, om et spil på 40 kan mere, kommer efter 30 s, 4 min og så hvert 16. min, og er kortere.
     - *Prism5's frame generation:* FSR 3.1 uden bevægelsesvektorer blev målt i Linux-udgaven: vores egen lå foran i 5 af 6 klip. LSFG 4 har vi nu. MOTION kræver spillets egne vektorer og dybde.
   - **Set på konsollen 29. december 2026 kl. 17:33 (0.29):** Phantom Blade Zero beder selv om 60 Hz (`ConfigureOutput(1)`, op til 3 gange) og bliver nu på 120: 30 blev til 60 med vores egen. Med Lossless stoppede det, fordi spillet kan optage et billede, før det forriges liste er sendt. Hades: anden start er hurtig. Kingdom Come: konsollen gav ikke plads helt oppe ved enden (80020023). Tegningen måles til 119-120 i sekundet, også når spillet laver 30. Lossless ser bedst ud i Wolverine.
   - **0.30:** (1) Op til fire af spillets lister kan vente på at blive sendt (`queue`). (2) Lossless Scaling er selve frame generation, når pakken ligger der; ét valg i appen. Kan den ikke bruges, eller koster den for meget, tager vores egen over midt i spillet (`INSTEAD`). (3) Skærmen måles, før den regnes for 60 Hz, så et spil, der bare er langsomt, ikke misforstås. (4) Kingdom Come: vores hukommelse tages fra enden af det største ledige stykke. (5) Tiden for Lossless måles for hele arbejdet.
   - **0.31, FPS-panel (29. december 2026):** `helper/panel.c` (tal og søjler, 128 x 32 prikker) og `framegen/veyamux/panel.hlsl`. Det tegnes over vores billeder og spillets eget, når de er færdige. Tallene er konsollens egne: hvor mange billeder der er vist, og hvornår det sidste blev det (`sceVideoOutGetFlipStatus` ved hvert af spillets billeder). Ikke i konsollens brugerflade, for det lukkede et spil på 14.42 den 26. december. Komprimerede billeder skrives komprimeret (bit 20 i ord 6), ikke set på konsollen endnu.
   - **Twitch er bygget (29. december 2026), ikke prøvet på konsollen eller mod det rigtige Twitch** (herfra er der ingen adgang). `app/twitch/`, siderne er YouTubes (`Site` i `tube.h`):
     - Spørgsmålene er Twisperos (GPL-3.0). Intet login: de fulgte kanaler ligger i `/data/veyamux/twitch/twitch.json`.
     - **Reklamer** ligger i selve udsendelsens liste, så et adressefilter hjælper ikke. pixeltris' TwitchAdSolutions er arkiveret (5. marts 2026), og siden 24. november 2026 lægger Twitch
       reklamer i næsten alle spillertyper på én gang. `live.cpp` følger derfor de vedligeholdte: Helli24/TwitchAdSolutions (MIT) og Purple AdBlocks målinger (Apache-2.0,
       `docs/findings/2026-12-10-archive-fallback.md`, `2026-12-11-ad-census.md`). Uden login: `embed` uden enheds-id får færrest reklamer i starten, og midtvejs var en anden spillertype
       ren i 9 af 44 pauser, men Twitchs egen optagelse af udsendelsen i 26 af 26. Rækkefølge: optagelsen, `site`/android, `popout`, `autoplay` (360 linjer).
     - Optagelsen har samme billeder med samme tider, men i stykker på ti sekunder og lidt bagefter. Derfor begynder en udsendelse 14 sekunder bagude, og det første stykke skæres til ved et
       helt billede (`cut`), så skiftet ikke ses. Chatten holdes tilbage lige så længe.
     - Et stykke, Twitch ikke selv kalder `live`, eller som ligger i en reklames tid, forlader aldrig klassen. Har kanalen ingen offentlig optagelse, og har alle lister reklamer, ventes der på det
       første besøg, for kun dér får de ende. Ingen proxyer: de ville sende alt gennem fremmede.
     - Passer det næste stykke ikke til det forrige (størrelse, hul, egen tid), slutter strømmen, og siden åbner den igen (`goesOn`).
     - Virker det ikke længere, siger loggen `twitch: ...`. Se efter nyt i Helli24/TwitchAdSolutions og Purple AdBlock og nye spørgsmål i Twispero.
   - **0.32 (30. december 2026), efter loggen fra 29. december kl. 23:27:** Brugeren vælger VeyAmux' egen frame generation; Lossless Scaling er taget helt ud (den ligger i historikken til og med 09f6233).
     - **FPS-panelet var uden tal:** skyggekoden slår prikkerne op én for én (`buffer_load offen`), og en buffer beskrevet i stykker på 16 bytes giver da kun nuller. Nu beskrives den i bytes.
     - **Phantom Blade Zero uden frame generation ("no room for our commands (0)"):** panelet gjorde listen 2091 ord lang, og 1974 gik an. Formentlig giver spillet højst 2048 ord ad gangen.
       `tidy` i `frames.c` fjerner indstillinger, chippen kender i forvejen: 1077 ord med panel.
     - **Hukommelse:** et spil med tre billeder, der levner lidt, får to af vores i stedet for tre (`turns`): 89 MiB i stedet for 121. Kingdom Come havde 98 MiB i ét stykke, så nu er der plads til
       at tage den først. Om spillet kan undvære dem, vides først på konsollen. Gamle linjer med " alone" i `tight_memory.txt` gælder ikke længere; den nye hedder " left".
     - Billederne kan ikke gøres mindre med komprimering: chippens egen (DCC) sparer båndbredde, men skal have fuld plads og nøglerne oveni. Det næste, der kan spares, er `still` (8 MiB) og felterne.
   - **30/12 (hjælper 0.33):** Kingdom Come efterlader 2 MiB grafikhukommelse, og med 88 MiB taget fra starter det ikke. Derfor kan panelet nu stå alene (`hook_alone`, `frames_alone`): 256 KiB, eller 2,8 MiB af konsollens anden slags hukommelse, når der er plads, så chippen også kan se på billederne. Loggen siger, hvor meget af den der er. Vores egne billeder kan formentlig ikke ligge dér, da skærmen kræver direkte hukommelse; det er ikke prøvet.
   - **30/12, retrospil:** reglerne fra Linux (`app/titles.cpp`): BIOS-filer, titler, regioner, flere diske som ét spil (listen hedder som første disk, så gamle gemte spil findes), FBNeos navneliste og covers fra libretro. FBNeos liste skriver `isbios` før `name`, og nogle spil har en kommentar før titlen: Linux-udgavens mønster overser begge dele.
   - **30/12, Twitch-login:** Twitchs egen vej for fjernsyn (`app/twitch/account.cpp`) med VeyAmux' eget offentlige Client ID og kun retten til at læse, hvem man følger.
   - **30/12, HUD-lås (hjælper 0.34):** den fandtes, men slap bogstaver over lyse flader, og stykker af HUD'en blev trukket ud i det, der bevæger sig. Nu husker `still.hlsl`, hvad der én gang er kendt som HUD, til det ændrer sig; `held.hlsl` laver et groft kort (1 punkt for 8 x 8), så kun steder ved en HUD koster noget; og `between.hlsl` tager aldrig bevægelse fra et sted, der står stille. Panelets plads kendes på forhånd. Målt med `tools/fg-quality.sh`: et klip med HUD 37,50 -> 41,39 dB, ved siden af panelet 28,6 -> 43,1 dB, klip uden HUD uændret, flimmer 32,54 -> 32,84 dB.
   - **30/12, efter gennemgangen (hjælper 0.35):** kan frame generation eller et CRT-look ikke bruges i et spil, ender det ikke længere på 60 Hz: `over()` i `helper/director.c` går videre med kun skærmen (`look = -1`). Falder et spil selv fra 60 til 30, skiftes kun tempoet, og vores bliver stående; der prøves igen efter 2, 4, 8, 15 og så hvert 30. sekund. Ved 46-58 fps er vores billede nu af det øjeblik, det vises i (`moment()`: ved 50 fps 0,58 af vejen, ikke 0,5), for spillets eget står længere end vores.
   - **30/12, biblioteker:** FFmpeg 7.1.6, dav1d 1.6.0, curl 8.24.0, Mbed TLS 3.6.8, moonlight-common-c 44e770a. Den nye curl giver op, hvis den ikke kan lave et rør eller sætte SO_NOSIGPIPE; begge dele er taget ud i `installer/net.sh`, og `tests/title_net.c` nægter dem nu.
   - **30/12, nyt i appen:** film og streams forstørres langs kanterne (SGSR 1, `shaders/glsl/veyamux/sgsr.glsl`); lyden fra Moonlight har sit eget lager (`app/live/reserve.h`); touchpad og bevægelse sendes til PC'en; ni gemmepladser med billede, spol tilbage (`app/rewind.h`) og egne knapper i retrospil; søgning i Jellyfin og Plex, *Mine film* fra konsollen og USB (`app/media/files.cpp`), undertekster i fire størrelser.
   - **30/12 aften, HUD-lås (hjælper 0.36):** en video fra GTA III viste, at kun *kanterne* blev låst: fyldet i hjerte, knytnæve og plade blev regnet for verden og trukket med, når kameraet drejede (ca. 95 punkter pr. billede). `held.hlsl` regner nu også et ensfarvet, stillestående felt for HUD, når det er omsluttet af låste kanter på mindst tre sider (op til 256 punkter væk i 4K), og `between.hlsl` tager hverken bevægelse fra eller til det. En himmel står også stille, men er ikke omsluttet, så tynde master på den forsvinder ikke. Efterprøvet på spillets egne billeder fra videoen; HUD-klippet 41,39 -> 42,23 dB.
   - **30/12 aften, PS4-spil (hjælper 0.37):** frame generation og SGSR 1, valgt for hvert spil. *Ikke set på konsollen endnu.*
     - `frames_build_old` lægger de samme trin som i PS5-spil til PS4'ens chip og kan gøre både vores og spillets eget billede 3840 bredt. I en model af chippen (`tests/gcn.h`, `tests/old_fg_test.c`) er resultatet det samme som Vulkans (0,06 af 255 fra).
     - `hook.c` (`old_*`): vores billeder får deres egne pladser sidst blandt konsollens 16. For hvert af spillets billeder går der to lister afsted: vores arbejde og skiftet til vores, så en liste med kun konsollens plads til spillets eget. Spillet ser hverken vores billeder eller deres antal. Tager spillet sine skærmbilleder forfra, meldes vores ud først.
     - Med store billeder vises spillets egne buffere aldrig, så det kan ikke selv mærke, hvor langt skærmen er: det holdes i stedet igen, når for meget venter (`old_hold`).
     - Siger konsollen nej til 4K (et spil, der kører som på en almindelig PS4), bruges frame generation uden opskalering; koden står i loggen.
     - 120 Hz bruges, hvis konsollens bibliotek til PS4-spil har samme kald som til PS5-spil og tilbyder det; loggen siger, hvilke kald der er. Ellers er 60 Hz grænsen: 30 bliver til 60, og et spil på 60 får kun opskalering, indtil det falder.
   - **30/12 kl. 22, de første PS4-logge (hjælper 0.38):** HUD-lås, R3 og SGSR 1 i retro virker på konsollen; ingen af de to PS4-spil fik frame generation.
     - *The Order: 1886:* krogen kom ind, men spillet viser alle sine billeder med `sceVideoOutSubmitFlip` (mode 3). `old_video` sender nu vores arbejde med `sceGnmSubmitAndFlipCommandBuffers`, med en plads til konsollen, vi selv laver (NOP `c03e1000 68750777`, 64 ord). Siger konsollen nej, bruges spillets egen vej.
     - *Watch Dogs:* mindst én af pegepindene blev ikke fundet. Den sandsynlige grund er, at ældre PS4-programmer er lavet til ét sted (`0x400000`), så deres tabeller tæller fra 0: `room_lowest` læser det fra filens hoved. *Ikke bekræftet:* findes pegepinden stadig ikke, skriver loggen tabellens tal.
     - *Panelet* er med i PS4-spil, også med CRT, og også når ingen af vores billeder vises.
   - **Opskalering er kun til PS4-spil, retro, film og streams.** PS5-spillene i loggene tegner alle 3840 x 2160 selv. Retrospil har SGSR 1 som eneste valg ved siden af skarpe punkter og CRT (`Crt::enlarge`), også sammen med frame generation.
   - **31/12, hjælper 0.39, ikke set på konsollen endnu:**
     - *PS4-spil altid i en 120 Hz-ramme med VRR:* `OLD_SCREEN` sættes for alle PS4-spil, også uden frame generation (`OLD_ONLY`: intet andet røres, ingen hukommelse tages). Ægte PS5-id'er kendes i `veyd_ps4`; alt andet regnes for PS4.
     - *GTA VI:* to af vores billeder tog den sidste hukommelse, og spillet lukkede efter 2 sekunder. Nu tages pladsen (88 MiB), før spillet selv tager sin, og spillet får at vide, at der er 256 MiB mindre. Lukker et spil sig selv inden for 10 sekunder, huskes det, og næste start går et trin ned; sidste trin er kun 120 Hz.
   - **31/12, HDR i VeyAmux selv, ikke set på konsollen endnu:**
     - Samme fem billeder som før, set som 10 bit (`VK_KHR_swapchain_mutable_format`), og konsollen får besked med `sceVideoOutSubmitChangeBufferAttribute2` og formatet `0x8100070400000000` (BGR 10 bit, BT.2020, PQ; vist at virke af EVO Player). Ingen ændring i driveren og ingen ekstra skærmhukommelse. `app/screen.cpp`.
     - Alt tegnes først i 16 bit med plads over hvid (`canvas_`), og `hdr.frag` laver det om til PQ. Uden HDR er vejen præcis som før.
     - *Automatisk* bliver kun ved, hvis `sceVideoOutGetOutputStatus` siger HDR inden for 10 sekunder. Dør VeyAmux, før det er set, er HDR slået fra næste gang (`hdr-tried`).
     - Film, YouTube (VP9.2) og Moonlight (HEVC Main10) beholder deres 10 bit PQ hele vejen, også gennem frame generation. Sender pc'en 10 bit uden HDR, regnes det for almindelig farve.
     - *SDR til HDR* løfter kun det lyseste (fra omkring halv styrke og op, til 650 nits), alle tre farver lige meget. Tekst og menuer røres ikke.
     - Kontrolleret på pc: menuerne er ens med og uden HDR (0,7 af 255 i snit), og en films 16 gråtrin kommer ud med præcis de PQ-tal, de har i filen.
   - **31/12, hjælper 0.40: vejen ind uden tabeller, og PS4-spil i rigtig fart på 120 Hz. Ikke set på konsollen endnu:**
     - *Søgning efter pegepinde* (`imports_search`, `fg_search`): siger spillets tabeller ikke, hvor en pegepind ligger, slås konsollens funktion op, og spillets egne dataområder læses igennem efter præcis den adresse. Idéen er edgar1016's (ps-patch-system 5ba1f3b). Kun programmet og dets egne moduler, aldrig kode og aldrig konsollens. Det, tabellerne siger, bruges først. Gælder også PS5-spil. Loggen: "the tables do not say where".
     - En pegepind, der peger ind i spillet selv i mere end 1,5 s, er ikke en pegepind; før ventede hjælperen for evigt på den.
     - *Tvillingen:* PS4 Pro-udgaven af grafikbiblioteket har de samme funktioner et andet sted. Begge godkendes nu.
     - *Rigtig fart:* PS4-spil, der venter på en skærmopdatering eller tæller dem (`sceVideoOutWaitVblank`, `sceVideoOutGetVblankStatus`), ville gå dobbelt så hurtigt på 120 Hz. De får hver anden (`old_wait`, `old_refreshes`). Spil, der bruger `sceVideoOutAddVblankEvent`, er *ikke* dækket; loggen siger, om et spil har kaldet ("it keeps time by").
     - ps-patch-system beder også PS4-spil om 120 Hz med mode 15 og de samme to kald som os, så vejen findes i konsollens bibliotek til PS4-spil.
   - **31/12, set på konsollen (0.3.1-1798684859), og rettet i hjælper 0.41 (ikke set endnu):**
     - *HDR blev afvist:* `0x80290003`. EVO Player har fundet årsagen: konsollen giver kun HDR til titler, der er tilføjet med `0x20000000` i `attribute`. Det, brugeren så, var altså almindelig farve. Nu siger *Indstillinger → HDR*, hvad der skal gøres: VeyAmux skriver bitten i `param.json`, og titlen tilføjes igen i ShadowMount+. En opdatering ændrer den aldrig selv, da konsollen kan afvise en titel, hvis fil ikke passer med det noterede.
     - *Watch Dogs og Another World:* konsollen noterer 0 som plads for et program, der er lavet til ét sted. Det ligger på 0x400000; vi ledte 4 MiB forkert, både i tabellerne og i søgningen (`placed`).
     - *The Order: 1886:* `sceGnmSubmitAndFlipCommandBuffers` var ikke at finde 113 ms efter start. Der spørges nu, til den er der (`fn_give`).
     - *The Order kørte 60 i stedet for 30 på 120 Hz:* et PS4-biblioteks billedtakt går kun til 2, og vi bad om 3. Krogen holder nu selv spillet til 30 eller 20 (`old_slow`).
     - *GTA VI lukker også med mindre hukommelse*, og *Kingdom Come* har kun 2 MiB. Nu tages alt vores af den anden slags hukommelse (flexible; Kingdom Come har 370 MiB), og intet af grafikhukommelsen. Om skærmen viser billeder derfra, er et forsøg: siger konsollen nej, kører spillet videre med panelet eller kun 120 Hz. For GTA VI skriver loggen, hvad spillet beder om, så næste skridt kan bygges på det.
     - Virker allerede: Wolverine, Phantom Blade Zero, ACE COMBAT 8 og GTA III med frame generation; Castlevania i 120 Hz med rigtig fart.
   - **31/12 aften, set på konsollen (0.3.1-1798720712), og rettet i hjælper 0.42 (ikke set endnu):**
     - HDR virker (0x00000000, fjernsynet får HDR). Kingdom Come og GTA VI kører med panelet.
     - *The Order låst på "48":* vores egen fejl fra 0.41. `old_slow` talte skærmens opdateringer, og med VRR varer en opdatering 8-21 ms, så spillet blev holdt for længe (14 billeder i sekundet), og skærmen gik ned på 48-56. Alt, der holder tempo i PS4-spil (`old_slow`, `old_wait`, `old_refreshes`), går nu efter konsollens ur (`sceKernelGetProcessTime`). Det opdigtede spil har fået en skærm med VRR.
     - *The Order fik ingen frame generation:* `sceGnmSubmitAndFlipCommandBuffers` var ikke i biblioteket med det kendte navn i 20 s. Nu ledes der i alle konsollens biblioteker efter navnets kode (`imports_function`), og en pegepind godkendes, når den fører ind i et af dem (`imports_console`). Loggen skriver bibliotekernes navne.
     - *Another World:* opgivet efter 0,1 s, fordi pegepindene ikke var fyldt ud. Nu prøves der i 6 s.
     - *Watch Dogs:* linjerne manglede, fordi "shown by" fyldte loggen. Den skrives nu én gang.
     - *Kingdom Come og GTA VI:* skærmen viser ingen billeder fra flexible memory (0x80290013), så den vej er taget ud igen. De får kun panelet og 120 Hz. Kingdom Come har tre skærmbilleder, og der kan vores måske lånes plads i spillets egne, med en kopi i flexible memory (370 MiB fri). GTA VI har kun to, så dér skal der grafikhukommelse til. Loggen skriver nu, hvad de beder om, også efter starten, og hvilke kald de bruger.
   - **31/12 sent, set på konsollen (0.3.1-1798753312), og rettet i hjælper 0.43 (ikke set endnu):**
     - *The Order* holder 30, og vejen ind virker helt til arbejdet på chippen; så frøs spillet ved vores første liste. To mulige årsager, begge rettet: (1) Vores liste stod alene og gik ud fra, at spillet havde sagt, hvilke dele af chippen der må arbejde (`COMPUTE_STATIC_THREAD_MGMT`); med ingen venter chippen for evigt. Nu siger listen det selv (`old_ready`). (2) `sceGnmSubmitAndFlipCommandBuffers` blev fundet i et bibliotek, vi ikke kender. Nu bruges spillets eget kald til at sende lister (`sceGnmSubmitCommandBuffers`), der ventes på, at chippen er færdig (højst 0,1 s, tre gange), og billederne bedes der om på spillets egen måde. Loggen siger, hvor langt chippen nåede.
     - *Another World og Watch Dogs:* pegepindene er på plads efter 0,2 s, men der er kun 7168 og 5120 bytes ledige bag koden; vores fylder 8,6 KB. Nu går nogle få linjer ind først (`hook_ask`): spillets egen tråd henter 64 KiB, venter, mens resten lægges derind, og går videre. Lukker spillet af det, prøves det ikke igen.
     - *GTA VI kørte 2 minutter* med panel og 120 Hz. "asked for 0 times" var forkert: lytteren på hukommelseskaldene blev aldrig sat ind, fordi pladserne kun blev fyldt ud sammen med `cut`. Rettet; kun stykker på 16 MiB og derover skrives.
   - **1/1 2027, set på konsollen (0.3.1-1798759958), og rettet i hjælper 0.44 (ikke set endnu):**
     - *Another World:* det første PS4-spil med vores billeder på skærmen (2,4 ms hver). Vejen med ekstra plads (`hook_ask`) virker. Spillet laver selv 8-20 billeder i sekundet, og det kan frame generation ikke bruges til. Under 24 vises nu kun spillets egne, og vores kommer, når det laver flere (`SLOWEST`).
     - *The Order:* chippen laver vores arbejde, men først en runde senere ("done 39 of 99"). Lister bliver givet til chippen, når et spil siger, at billedet er færdigt (`sceGnmSubmitDone`). Det siges nu også bag vores. Er det ikke nok, kommer vores med i spillets egen omgang, lige før det siger det (`old_done`, `ahead`).
     - *Watch Dogs:* konsollen svarede ikke om en side, mens spillet blev lagt ud. Der spørges nu igen i op til 6 s.
     - *GTA VI:* `sceKernelAllocateMainDirectMemory` gik uden om noterne, så "1 stykke" var heller ikke hele sandheden. Alt over 16 MiB skrives nu, og hvor meget der er fri, mens spillet kører (`free_now`). Idé til næste skridt: den ubrugte ende af spillets egen pulje, som andre har gjort op til 1 GiB mindre.
     - *Hurtigere i gang:* hvordan et PS4-spils billeder ligger, huskes til næste gang.
   - **1/1 2027 kl. 14.51, set på konsollen (0.3.1-1798770761), og rettet i hjælper 0.45 (ikke set endnu):**
     - ***8 GB til PS4-spil fik konsollen til at gå ned og slukke. Funktionen er taget helt ud.*** Den ændrede et tal i kernens data, mens et spil blev lagt ud. Loggen slutter efter "is waited for", altså før eller lige ved selve ændringen; årsagen er ikke fundet. Den kommer ikke ind igen, medmindre årsagen er kendt.
     - *The Order* fik stadig ingen frame generation. Et opdigtet spil, hvor chippen allerede har det næste billede, når spillet beder om at få vist det nu, giver samme mønster som loggen: det næste venter på, at dette vises, vores liste står bag det, og vi holder dette billede tilbage, til vores er færdig. Ingen af dem kommer videre. Nu gives vores til chippen i det øjeblik, et billede meldes færdigt (`old_done`), altså foran det næste. Hvilket billede der er hvilket, siger chippen selv: den skriver nummeret på hvert, den er færdig med (`FRAMES_NOTED`, `old_learn`). Vejen vælges først, når den gamle er gået i stå én gang.
     - *Watch Dogs* laver nu selv 60 billeder i sekundet på skærmen med 120 Hz. Det er spillets egne, ikke frame generation. Det viser 1600 x 900 med rækker på 1664 pixels, og det blev afvist som en ukendt slags; det kendes nu. Der er kun 960 KiB grafikhukommelse fri, så der er ikke plads til vores billeder.
     - *Panelet i PS4-spil uden frame generation* (`old_alone`, `frames_alone_old`): 256 KiB, helst af den anden slags hukommelse.
     - *GTA VI* kørte uden problemer. Loggen skriver nu også, hvor meget spillet har fået i alt i stykker under 16 MiB.
   - **1/1 2027 kl. 17.15, set på konsollen (0.3.1-1798818942), og lavet om i hjælper 0.46 (ikke set endnu):**
     - *The Order:* uændret. Antagelsen i 0.45 var forkert: spillet siger næsten aldrig, at et billede er færdigt (493 gange på 880 billeder), så vores kom aldrig foran. Den vej er fjernet igen. Blokeringen selv er bekræftet af andre: v0idFPS (v0idwalker-ai855, GPL-3.0) har fundet den samme og laver ikke frame generation i den slags spil.
     - *Ny vej:* vores arbejde får sin egen kø ved siden af tegningen (`old_queue`; `sceGnmMapComputeQueue`, `sceGnmDingDong`), som spil selv bruger til beregninger, og som ikke venter på nogen. Ringen er de otte rum til kommandoer. Den kø har andre ord for en note (`RELEASE_MEM`) og kender ikke tegningens (`struct frames_old.beside`). Siger konsollen nej til en kø, gøres det som før. Loggen skriver køens nummer, og hvor langt den er læst.
     - *Watch Dogs* fik ikke panelet: hele de tredje 4 GiB er optaget, og PS4-shaderne kunne kun ligge der. Nu kan de, som PS5-spillenes, ligge i alle 4 GiB op til den 64.
     - *Another World:* gik fint ind, men var ikke med i denne log.
     - *GTA VI:* 13649 stykker under 16 MiB (866 MiB) og 5 større (288 MiB) med de kald, vi kender. Resten af de ca. 6 GiB kommer en anden vej, sandsynligvis den pulje, FGNG og ps5-mvfg gør mindre ved at rette tal i netop dette spils kode i hukommelsen. Det er en rettelse til ét spil, og den slags bruges ikke (brugerens valg 1/1).
   - **Senest spillet:** × på et af de fem spil åbner nu samme valg som under Spil (frame generation, SGSR 1, CRT). Retrospil har ét fælles valg, som i deres menu; spil fra en pc har kun frame generation. Xbox Cloud og GeForce NOW starter som før.
   - **Links gennemgået 1/1 2027.** Nyt, der kan bruges senere: EVO Player fletter 1080i (bf2ba57) og retter lyd i fuldt område (90e7d16); PS5_Mesa retter et kapløb, når chippens tæller læses (a5d38ab), og vores driver bygger på samme kode; FGNG 1.0.1 og ps5-freesync-vrr-unlock holder skærmen i gang under 48 billeder (LFC), kun nødvendigt for spil uden frame generation. NeoEnabler 0.9.2, Malice-Menu, OpenNOW 0.4.15, PSBox og TizenTube: intet til os nu. LPZ, Prism5, VCFG, onionHEN, ps-patch-system: uændrede siden sidst.
   - **1/1 2027 kl. 21.53, set på konsollen (0.3.1-1798826952): gennembrud i PS4-spil.** The Order: 1886 kører 30 → 60 med frame generation i vores egen kø på chippen (kø 56, 2,55 ms pr. billede, 1814 billeder vist, 0 sprunget over, skærmen 119 Hz). Watch Dogs har panel og kører selv 60. Senest spillet virker.
   - **Hjælper 0.47 (ikke set endnu): plads i spil, der tager al grafikhukommelse.**
     - *GTA VI:* FGNG, ps5-mvfg og LPZ gør spillets pulje mindre ved at rette en konstant ti steder i koden. På 14.42 er koden låst, og skrives der i den, genstarter konsollen, så den vej bruges ikke. Men spillet fører regnskab i almindelige data: så meget er i brug, og der bedes ikke om mere, når det når 6236 MiB. Vores forbrug lægges til dér (`book`, `lent`), inde fra spillet og udeleligt, og kun når det ligner et regnskab (taget i brug, over 0, højst det største hidtil og grænsen). Versionen kendes på, hvor to af spillets pegepinde ligger (01.003.001, som brugeren har, og 01.002.001; stederne er FGNG's, GPL-3.0). Går det galt, skrives ` account` i `full_memory.txt`, og næste start er som før. En ny version af spillet skal have nye steder. Brugeren sagde ja til dette 1/1; spillets filer og kode røres ikke.
     - *Alle PS5-spil med tre eller fire skærmbilleder (Kingdom Come: 2 MiB fri, 370 MiB af den anden slags):* vores billede tegnes i spillets eget næste billede (`loan`), som lige er gået af skærmen; resten af arbejdet ligger i den anden slags hukommelse. Spillet får først at vide, at dets billede er på skærmen, når vores er væk, så det ikke tegner oven i vores. Ikke til komprimerede billeder, og ikke til spil med kun to.
     - Spil med to billeder og al hukommelse taget, som ikke er GTA VI, har stadig ingen vej.
   - **1/1 2027 kl. 23.48, set på konsollen (0.3.1-1798842496), og rettet i hjælper 0.48 (ikke set endnu):**
     - *The Order* kører stadig 30 → 60 (1815 billeder vist, 0 sprunget over).
     - *Kingdom Come:* lånet virker (2,34 ms, 1814 billeder vist, 0 sprunget over), men efter 30 s kom en tung scene: 39 billeder i sekundet med vores, 60 uden, og så blev frame generation slået fra for altid. Spillet venter op til én opdatering længere på det billede, det låner os. Nu er det en pause: 15 s med spillets egne billeder, så vores igen, og dobbelt så længe hver gang (højst 240 s). Kun efter tre korte forsøg i træk (under 25 s) stopper det helt. Gælder alle spil.
     - *GTA VI* blev sort: det fik nej til 68 og 66 MiB. Regnskabet var rigtigt læst (400 MiB), men det siger kun, hvor meget af puljen der er i brug. Selve puljen (6236 MiB) tages i ét stykke ved start gennem en anden pegepind end den, vi lytter på, så vores 88 MiB manglede stadig. Uden os er der 1 MiB til overs.
     - *Ny vej i GTA VI (`give_back`):* når spillet får nej, efter at vores er taget, findes puljen med `sceKernelDirectMemoryQuery` (præcis 6236 MiB i ét stykke), dens yderste ende gives tilbage med `sceKernelReleaseDirectMemory`, spillets ønske prøves igen, og regnskabet hæves tilsvarende plus 32 MiB. Højst 256 MiB. Ukendt: om spillet selv bruger den yderste ende; så lukker spillet, det noteres som ` pool` i `full_memory.txt`, og næste start er uden. Kode og filer røres ikke.
     - *Idé til spil med to billeder:* giv spillet af den anden slags hukommelse, hvor det ikke er skærmbilleder, så der bliver grafikhukommelse fri til vores.
   - **2/1 2027: dørvagt ved spillets første kald, og nexHEN (hjælper 0.49, ikke set på konsollen endnu).** Idéen er fra nexHEN 2.00 (ItsJokerZz, GPL-3.0-or-later); koden er vores egen.
     - *Dørvagten* (`hook_guard`, sektionen `vey_guard`, 241 bytes): `_init_env` eller `atexit` er det første, et program kalder. Pegepinden dertil byttes, lige når konsollen har udfyldt den. Er resten inde, før spillet når dertil, mærker det intet; ellers venter dets tråd, højst 3 s, og går så videre af sig selv. Processen stoppes ikke, og koden røres ikke.
     - *For lidt plads:* mens spillet venter, henter dets egen tråd 64 KiB til os, også i PS5-spil. Får det ingen, ryddes vagten væk, og det gøres som før. `no_guard.txt`: spil, der lukkede inden for 10 s efter at have ventet; de holdes ikke igen.
     - *Linjer i loggen:* "the game's first call, N ms after it was seen: ...".
     - *nexHEN* (`helper/nexhen.h`; kommandoen `NEXHEN AUTO/OFF`; Indstillinger, "Samarbejd med nexHEN"): starter nexHEN selv et plugin eller en rettelse i spillet, overlades starten til den (begge bruger det samme første kald). Dens egen 120 Hz bytter `sceVideoOutRegisterBuffers`, som VeyAmux skal bruge i PS4-spil, så den slås fra 1,5 s før start og til igen bagefter (port 9030; `nexhen_120hz` husker det, hvis hjælperen stopper).
     - *Ikke et fundament:* nexHEN går samme vej ind i låste PS5-spil som vi, og dens ekstra hukommelse gælder kun PS4-spil. Den slås aldrig til herfra; den ligner de 8 GB, der slukkede konsollen.
     - Filer i spil røres ikke, og rettelser lavet til ét bestemt spil bruges ikke (brugerens valg 1/1).
   - **SDR til HDR i konsollens egne spil mangler.** Planen: spillets billeder laves om på deres egen plads, lige før de vises, og hele sættet skifter format; en prøve af nogle punkter afgør, om et billede allerede er lavet om. Det begyndes først, når skiftet er set virke i VeyAmux selv.
   - **Næste:** en log fra PS4-spil på konsollen. Og 40 billeder i sekundet jævnt på VRR.
   - Prøvet på pc: `tests/frames_test.c` og `tests/director_test.c` med et opdigtet spil, en model af chippen og af skærmen, og 14 slags fejl.
   - **Ukendt på konsollen:** farten på base-PS5, hviletilstand mens det kører, HDR, og om spillet tåler to visninger pr. billede.
   - Plads: noterne fylder nu 1,8 KB, så i GTA VI ved siden af Leonida er der ikke plads til begge.
6. **Flere spil,** en profil pr. spil, og valget i VeyAmux' launcher.
7. **Emulatorer:** 48 kerner er med, også N64, Dreamcast og PSP (se nedenfor). *Klar til test.*
8. Senere, ét ad gangen: Xbox Cloud, GeForce NOW, YouTube; Retro TV og opskalering.

7a. **RetroAchievements og netspil** (27. december 2026), som i Linux-udgaven. *Bygget, ikke prøvet på konsollen.*
   - `app/achievements.cpp` (rcheevos 12.5): softcore. Kun kontoens nøgle gemmes (`/data/veyamux/achievements`, kun læsbar for VeyAmux), aldrig adgangskoden.
     Prøvet mod en opdigtet server; den rigtige har ikke været prøvet endnu.
   - `app/netplay.cpp` er Linux' `RetroNetplay` med samme protokol (TCP 55435). PS5 og pc kan spille sammen, hvis emulatorens navn og version og
     spilfilen er ens. Under netspil kan man ikke gemme, hente eller sætte på pause. Gæstens egne gemte spil røres ikke.
   - `tests/online_test.cpp` kører begge dele med den rigtige `RetroPlayer`: to programmer, der spiller sammen, skal vise præcis de samme billeder.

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
  Først relevant i trin 6, i en profil til et spil, hvor de data er fundet.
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
