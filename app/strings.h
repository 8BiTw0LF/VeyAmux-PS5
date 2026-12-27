// The interface's texts in 8 languages: English, Danish, German, Spanish, French, Swedish, Norwegian, Russian.
#pragma once
#include <string_view>

namespace vey {

inline constexpr const char *kLanguages[8] = { "en", "da", "de", "es", "fr", "sv", "nb", "ru" };
inline constexpr const char *kLanguageNames[8] = { "English", "Dansk", "Deutsch", "Español", "Français", "Svenska", "Norsk", "Русский" };

struct Text { const char *in[8]; };
#define T(name, en, da, de, es, fr, sv, nb, ru) inline constexpr Text name{ { en, da, de, es, fr, sv, nb, ru } };
namespace tr {
T(headline, "What do you want to play?", "Hvad vil du spille?", "Was möchtest du spielen?", "¿A qué quieres jugar?", "À quoi veux-tu jouer ?", "Vad vill du spela?", "Hva vil du spille?", "Во что хотите поиграть?")
T(games, "Games", "Spil", "Spiele", "Juegos", "Jeux", "Spel", "Spill", "Игры")
T(gamesSub, "The games installed on this console", "Spillene på denne konsol", "Die Spiele auf dieser Konsole", "Los juegos de esta consola", "Les jeux installés sur cette console", "Spelen på den här konsolen", "Spillene på denne konsollen", "Игры, установленные на этой консоли")
T(remote, "Remote Play", "Remote Play", "Remote Play", "Juego remoto", "Jeu à distance", "Remote Play", "Remote Play", "Удалённая игра")
T(remoteSub, "Xbox Cloud, GeForce NOW and Moonlight", "Xbox Cloud, GeForce NOW og Moonlight", "Xbox Cloud, GeForce NOW und Moonlight", "Xbox Cloud, GeForce NOW y Moonlight", "Xbox Cloud, GeForce NOW et Moonlight", "Xbox Cloud, GeForce NOW och Moonlight", "Xbox Cloud, GeForce NOW og Moonlight", "Xbox Cloud, GeForce NOW и Moonlight")
T(stream, "Streaming", "Streaming", "Streaming", "Streaming", "Streaming", "Streaming", "Strømming", "Стриминг")
T(streamSub, "Jellyfin, Plex and YouTube", "Jellyfin, Plex og YouTube", "Jellyfin, Plex und YouTube", "Jellyfin, Plex y YouTube", "Jellyfin, Plex et YouTube", "Jellyfin, Plex och YouTube", "Jellyfin, Plex og YouTube", "Jellyfin, Plex и YouTube")
T(open, "Open", "Åbn", "Öffnen", "Abrir", "Ouvrir", "Öppna", "Åpne", "Открыть")
T(notInstalled, "Not installed", "Ikke installeret", "Nicht installiert", "No instalado", "Non installé", "Inte installerad", "Ikke installert", "Не установлено")
T(fromStore, "Install it from PlayStation Store.", "Installér den fra PlayStation Store.", "Installiere sie aus dem PlayStation Store.", "Instálala desde PlayStation Store.", "Installe-la depuis le PlayStation Store.", "Installera den från PlayStation Store.", "Installer den fra PlayStation Store.", "Установите из PlayStation Store.")
T(fromWeb, "Free and made by others:", "Gratis og lavet af andre:", "Kostenlos und von anderen entwickelt:", "Gratis y hecha por otros:", "Gratuite et créée par d'autres :", "Gratis och gjord av andra:", "Gratis og laget av andre:", "Бесплатно, от других авторов:")
T(appRefused, "The app could not be opened", "Appen kunne ikke åbnes", "Die App konnte nicht geöffnet werden", "No se pudo abrir la aplicación", "L'application n'a pas pu être ouverte", "Appen kunde inte öppnas", "Appen kunne ikke åpnes", "Не удалось открыть приложение")
T(settings, "Settings", "Indstillinger", "Einstellungen", "Ajustes", "Réglages", "Inställningar", "Innstillinger", "Настройки")
T(tryTitle, "Try frame generation", "Prøv frame generation", "Frame Generation ausprobieren", "Prueba la generación de fotogramas", "Essaie la génération d'images", "Prova bildgenerering", "Prøv bildegenerering", "Попробуйте генерацию кадров")
T(trySub, "Abyssal Garden, a world under water that is hard to get right: without generated frames on the left, with them on the right. Swim with the sticks.",
  "Abyssal Garden, en undervandsverden, der er svær at ramme rigtigt: uden genererede billeder til venstre, med dem til højre. Svøm med styrepindene.",
  "Abyssal Garden, eine schwierige Welt unter Wasser: links ohne erzeugte Bilder, rechts mit ihnen. Schwimme mit den Sticks.",
  "Abyssal Garden, un mundo submarino difícil de clavar: a la izquierda sin fotogramas generados, a la derecha con ellos. Nada con los joysticks.",
  "Abyssal Garden, un monde sous-marin difficile à bien rendre : sans images générées à gauche, avec à droite. Nage avec les sticks.",
  "Abyssal Garden, en svår värld under vatten: utan genererade bilder till vänster, med dem till höger. Simma med spakarna.",
  "Abyssal Garden, en vanskelig verden under vann: uten genererte bilder til venstre, med dem til høyre. Svøm med stikkene.",
  "Abyssal Garden, сложный подводный мир: слева без сгенерированных кадров, справа с ними. Плавайте стиками.")
T(building, "The world under water is being built", "Undervandsverdenen bygges", "Die Unterwasserwelt entsteht", "Se está creando el mundo submarino", "Le monde sous-marin se construit", "Undervattensvärlden byggs", "Undervannsverdenen bygges", "Создаётся подводный мир")
T(choose, "Choose", "Vælg", "Auswählen", "Elegir", "Choisir", "Välj", "Velg", "Выбрать")
T(back, "Back", "Tilbage", "Zurück", "Atrás", "Retour", "Tillbaka", "Tilbake", "Назад")
T(themeHint, "Theme", "Tema", "Design", "Tema", "Thème", "Tema", "Tema", "Тема")
T(musicHint, "Music", "Musik", "Musik", "Música", "Musique", "Musik", "Musikk", "Музыка")
T(quit, "Quit VeyAmux", "Afslut VeyAmux", "VeyAmux beenden", "Salir de VeyAmux", "Quitter VeyAmux", "Avsluta VeyAmux", "Avslutt VeyAmux", "Закрыть VeyAmux")
T(start, "Start", "Start", "Starten", "Iniciar", "Lancer", "Starta", "Start", "Запустить")
T(again, "Look again", "Prøv igen", "Erneut suchen", "Buscar de nuevo", "Chercher à nouveau", "Sök igen", "Prøv igjen", "Искать снова")
T(looking, "Looking for your games …", "Leder efter dine spil …", "Deine Spiele werden gesucht …", "Buscando tus juegos…", "Recherche de tes jeux…", "Söker efter dina spel …", "Leter etter spillene dine …", "Поиск игр…")
T(lookingApps, "Looking for your apps …", "Leder efter dine apps …", "Deine Apps werden gesucht …", "Buscando tus aplicaciones…", "Recherche de tes applications…", "Söker efter dina appar …", "Leter etter appene dine …", "Поиск приложений…")
T(noHelper, "VeyAmux's helper is not running", "VeyAmux' hjælper kører ikke", "VeyAmux' Helfer läuft nicht", "El ayudante de VeyAmux no está activo", "L'assistant de VeyAmux n'est pas lancé", "VeyAmux hjälpare körs inte", "Hjelperen til VeyAmux kjører ikke", "Помощник VeyAmux не запущен")
T(noHelperSub, "Load veyamuxd.elf with your payload loader once after each start of the console. It lists the installed games and starts the one you pick.",
  "Indlæs veyamuxd.elf med din payload-loader én gang, hver gang konsollen er startet. Den finder de installerede spil og starter det, du vælger.",
  "Lade veyamuxd.elf nach jedem Start der Konsole einmal mit deinem Payload-Loader. Er findet die installierten Spiele und startet das gewählte.",
  "Carga veyamuxd.elf con tu cargador de payloads una vez tras cada arranque de la consola. Muestra los juegos instalados e inicia el que elijas.",
  "Charge veyamuxd.elf avec ton chargeur de payloads une fois après chaque démarrage de la console. Il liste les jeux installés et lance celui que tu choisis.",
  "Ladda veyamuxd.elf med din payload-laddare en gång efter varje start av konsolen. Den hittar de installerade spelen och startar det du väljer.",
  "Last inn veyamuxd.elf med payload-lasteren din én gang etter hver oppstart av konsollen. Den finner de installerte spillene og starter det du velger.",
  "Загружайте veyamuxd.elf загрузчиком payload один раз после каждого включения консоли. Он показывает установленные игры и запускает выбранную.")
T(noGames, "No installed games were found", "Der blev ikke fundet installerede spil", "Keine installierten Spiele gefunden", "No se encontraron juegos instalados", "Aucun jeu installé trouvé", "Inga installerade spel hittades", "Fant ingen installerte spill", "Установленные игры не найдены")
T(starting, "Starting …", "Starter …", "Wird gestartet …", "Iniciando…", "Lancement…", "Startar …", "Starter …", "Запуск…")
T(refused, "The game could not be started", "Spillet kunne ikke startes", "Das Spiel konnte nicht gestartet werden", "No se pudo iniciar el juego", "Le jeu n'a pas pu être lancé", "Spelet kunde inte startas", "Spillet kunne ikke startes", "Не удалось запустить игру")
T(without, "Without", "Uden", "Ohne", "Sin", "Sans", "Utan", "Uten", "Без")
T(with, "With VeyAmux", "Med VeyAmux", "Mit VeyAmux", "Con VeyAmux", "Avec VeyAmux", "Med VeyAmux", "Med VeyAmux", "С VeyAmux")
T(gameRate, "Game", "Spil", "Spiel", "Juego", "Jeu", "Spel", "Spill", "Игра")
T(factor, "Frames", "Billeder", "Bilder", "Fotogramas", "Images", "Bilder", "Bilder", "Кадры")
T(split, "Compare", "Sammenlign", "Vergleich", "Comparar", "Comparer", "Jämför", "Sammenlign", "Сравнение")
T(slow, "Slow motion", "Slowmotion", "Zeitlupe", "Cámara lenta", "Ralenti", "Slow motion", "Sakte film", "Замедление")
T(perFrame, "per generated frame", "pr. genereret billede", "pro erzeugtem Bild", "por fotograma generado", "par image générée", "per genererad bild", "per generert bilde", "на сгенерированный кадр")
T(noNetwork, "Frame generation could not start", "Frame generation kunne ikke starte", "Frame Generation konnte nicht starten", "No se pudo iniciar la generación de fotogramas", "La génération d'images n'a pas pu démarrer", "Bildgenereringen kunde inte starta", "Bildegenereringen kunne ikke starte", "Не удалось запустить генерацию кадров")
T(theme, "Theme", "Tema", "Design", "Tema", "Thème", "Tema", "Tema", "Тема")
T(language, "Language", "Sprog", "Sprache", "Idioma", "Langue", "Språk", "Språk", "Язык")
T(music, "Start music", "Startmusik", "Startmusik", "Música de inicio", "Musique d'accueil", "Startmusik", "Startmusikk", "Музыка")
T(volume, "Music volume", "Musikkens lydstyrke", "Musiklautstärke", "Volumen de la música", "Volume de la musique", "Musikvolym", "Musikkvolum", "Громкость музыки")
T(moving, "Moving background", "Levende baggrund", "Bewegter Hintergrund", "Fondo animado", "Fond animé", "Rörlig bakgrund", "Levende bakgrunn", "Живой фон")
T(on, "On", "Til", "Ein", "Sí", "Oui", "På", "På", "Вкл.")
T(off, "Off", "Fra", "Aus", "No", "Non", "Av", "Av", "Выкл.")
T(retro, "Retro games", "Retro-spil", "Retro-Spiele", "Juegos retro", "Jeux rétro", "Retrospel", "Retrospill", "Ретро-игры")
T(retroSub, "Your own old games, from cartridge to disc", "Dine egne gamle spil, fra kassette til disc", "Deine eigenen alten Spiele, vom Modul bis zur Disc", "Tus propios juegos antiguos, del cartucho al disco", "Tes propres anciens jeux, de la cartouche au disque", "Dina egna gamla spel, från kassett till skiva", "Dine egne gamle spill, fra kassett til plate", "Ваши старые игры, от картриджа до диска")
T(putGames, "Put your own games in this folder:", "Læg dine egne spil i denne mappe:", "Lege deine eigenen Spiele in diesen Ordner:", "Pon tus propios juegos en esta carpeta:", "Mets tes propres jeux dans ce dossier :", "Lägg dina egna spel i den här mappen:", "Legg dine egne spill i denne mappen:", "Положите свои игры в эту папку:")
T(orUsb, "or on a USB drive, in the folder", "eller på et USB-drev, i mappen", "oder auf ein USB-Laufwerk, in den Ordner", "o en una unidad USB, en la carpeta", "ou sur une clé USB, dans le dossier", "eller på ett USB-minne, i mappen", "eller på en USB-disk, i mappen", "или на USB-накопитель, в папку")
T(needsCore, "This system needs a core that does not come with VeyAmux. Put one of these, built for the PS5, in the cores folder:",
  "Dette system kræver en kerne, der ikke følger med VeyAmux. Læg en af disse, bygget til PS5, i mappen cores:",
  "Dieses System braucht einen Core, der nicht mit VeyAmux kommt. Lege einen davon, für die PS5 gebaut, in den Ordner cores:",
  "Este sistema necesita un núcleo que no viene con VeyAmux. Pon uno de estos, compilado para PS5, en la carpeta cores:",
  "Ce système a besoin d'un cœur non fourni avec VeyAmux. Mets l'un de ceux-ci, compilé pour la PS5, dans le dossier cores :",
  "Det här systemet behöver en kärna som inte följer med VeyAmux. Lägg en av dessa, byggd för PS5, i mappen cores:",
  "Dette systemet trenger en kjerne som ikke følger med VeyAmux. Legg en av disse, bygget for PS5, i mappen cores:",
  "Этой системе нужно ядро, которого нет в VeyAmux. Положите одно из них, собранное для PS5, в папку cores:")
T(needsBios, "A BIOS file is missing. Put your own copy in the bios folder, with one of these names:",
  "Der mangler en BIOS-fil. Læg din egen kopi i mappen bios med et af disse navne:",
  "Eine BIOS-Datei fehlt. Lege deine eigene Kopie in den Ordner bios, mit einem dieser Namen:",
  "Falta un archivo BIOS. Pon tu propia copia en la carpeta bios, con uno de estos nombres:",
  "Il manque un fichier BIOS. Mets ta propre copie dans le dossier bios, avec l'un de ces noms :",
  "En BIOS-fil saknas. Lägg din egen kopia i mappen bios med ett av dessa namn:",
  "En BIOS-fil mangler. Legg din egen kopi i mappen bios med ett av disse navnene:",
  "Не хватает файла BIOS. Положите свою копию в папку bios с одним из этих имён:")
T(betterBios, "Works without a BIOS, better with:", "Virker uden BIOS, bedre med:", "Läuft ohne BIOS, besser mit:", "Funciona sin BIOS, mejor con:", "Fonctionne sans BIOS, mieux avec :", "Fungerar utan BIOS, bättre med:", "Virker uten BIOS, bedre med:", "Работает без BIOS, лучше с:")
T(core, "Core", "Kerne", "Core", "Núcleo", "Cœur", "Kärna", "Kjerne", "Ядро")
T(readingFolders, "Reading your folders …", "Læser dine mapper …", "Deine Ordner werden gelesen …", "Leyendo tus carpetas…", "Lecture de tes dossiers…", "Läser dina mappar …", "Leser mappene dine …", "Чтение папок…")
T(play, "Play", "Spil", "Spielen", "Jugar", "Jouer", "Spela", "Spill", "Играть")
T(menuTip, "Hold the touch pad for the menu", "Hold touchpad'en nede for menuen", "Touchpad gedrückt halten: Menü", "Mantén pulsado el panel táctil para el menú", "Maintiens le pavé tactile pour le menu", "Håll in pekplattan för menyn", "Hold inne pekeplaten for menyen", "Удерживайте сенсорную панель для меню")
T(resume, "Go on playing", "Spil videre", "Weiterspielen", "Seguir jugando", "Continuer à jouer", "Spela vidare", "Spill videre", "Продолжить игру")
T(saveHere, "Save here", "Gem her", "Hier speichern", "Guardar aquí", "Sauvegarder ici", "Spara här", "Lagre her", "Сохранить здесь")
T(loadSaved, "Go back to the saved place", "Gå tilbage til det gemte sted", "Zurück zum gespeicherten Punkt", "Volver al punto guardado", "Revenir au point sauvegardé", "Gå tillbaka till det sparade", "Gå tilbake til det lagrede stedet", "Вернуться к сохранению")
T(restart, "Start the game over", "Start spillet forfra", "Spiel neu starten", "Reiniciar el juego", "Recommencer le jeu", "Starta om spelet", "Start spillet på nytt", "Начать игру заново")
T(nextDisc, "Next disc", "Næste disc", "Nächste Disc", "Disco siguiente", "Disque suivant", "Nästa skiva", "Neste plate", "Следующий диск")
T(screen, "Picture", "Billede", "Bild", "Imagen", "Image", "Bild", "Bilde", "Изображение")
T(sharp, "Sharp", "Skarpt", "Scharf", "Nítida", "Nette", "Skarp", "Skarpt", "Чёткое")
T(oldTv, "Old TV", "Gammelt tv", "Alter Fernseher", "Tele antigua", "Vieille télé", "Gammal tv", "Gammel TV", "Старый телевизор")
T(smooth, "Frame generation (120 Hz)", "Frame generation (120 Hz)", "Frame Generation (120 Hz)", "Generación de fotogramas (120 Hz)", "Génération d'images (120 Hz)", "Bildgenerering (120 Hz)", "Bildegenerering (120 Hz)", "Генерация кадров (120 Гц)")
T(update, "Update VeyAmux", "Opdater VeyAmux", "VeyAmux aktualisieren", "Actualizar VeyAmux", "Mettre à jour VeyAmux", "Uppdatera VeyAmux", "Oppdater VeyAmux", "Обновить VeyAmux")
T(testVersions, "Get test versions", "Hent testversioner", "Testversionen laden", "Recibir versiones de prueba", "Recevoir les versions de test", "Hämta testversioner", "Hent testversjoner", "Получать тестовые версии")
T(updChecking, "Looking for a new version ...", "Leder efter en ny version ...", "Suche nach einer neuen Version ...", "Buscando una versión nueva ...", "Recherche d'une nouvelle version ...", "Letar efter en ny version ...", "Ser etter en ny versjon ...", "Поиск новой версии ...")
T(updDownloading, "Downloading ...", "Henter ...", "Wird geladen ...", "Descargando ...", "Téléchargement ...", "Hämtar ...", "Laster ned ...", "Загрузка ...")
T(updUnpacking, "Checking and unpacking ...", "Tjekker og pakker ud ...", "Wird geprüft und entpackt ...", "Comprobando y descomprimiendo ...", "Vérification et décompression ...", "Kontrollerar och packar upp ...", "Sjekker og pakker ut ...", "Проверка и распаковка ...")
T(updReady, "VeyAmux closes now, updates and opens again by itself.", "VeyAmux lukker nu, opdaterer og åbner igen af sig selv.", "VeyAmux schließt sich jetzt, wird aktualisiert und öffnet sich von selbst wieder.", "VeyAmux se cierra ahora, se actualiza y se abre de nuevo solo.", "VeyAmux se ferme, se met à jour et se rouvre tout seul.", "VeyAmux stängs nu, uppdateras och öppnas igen av sig självt.", "VeyAmux lukkes nå, oppdateres og åpnes igjen av seg selv.", "VeyAmux сейчас закроется, обновится и откроется снова сам.")
T(updNewest, "You already have the newest version.", "Du har allerede den nyeste version.", "Du hast bereits die neueste Version.", "Ya tienes la versión más reciente.", "Tu as déjà la version la plus récente.", "Du har redan den senaste versionen.", "Du har allerede den nyeste versjonen.", "У вас уже новейшая версия.")
T(updNetwork, "GitHub could not be reached. Is the console online?", "GitHub kunne ikke nås. Er konsollen på nettet?", "GitHub ist nicht erreichbar. Ist die Konsole online?", "No se pudo conectar con GitHub. ¿Está la consola en línea?", "GitHub est injoignable. La console est-elle en ligne ?", "GitHub kunde inte nås. Är konsolen online?", "Fikk ikke kontakt med GitHub. Er konsollen på nett?", "GitHub недоступен. Консоль подключена к сети?")
T(updNone, "No version could be found on GitHub.", "Der blev ikke fundet en version på GitHub.", "Auf GitHub wurde keine Version gefunden.", "No se encontró ninguna versión en GitHub.", "Aucune version trouvée sur GitHub.", "Ingen version hittades på GitHub.", "Fant ingen versjon på GitHub.", "Версия на GitHub не найдена.")
T(updBroken, "The download was damaged. Nothing has been changed.", "Det hentede var beskadiget. Intet er ændret.", "Der Download war beschädigt. Es wurde nichts geändert.", "La descarga estaba dañada. No se ha cambiado nada.", "Le téléchargement était endommagé. Rien n'a été modifié.", "Det hämtade var skadat. Inget har ändrats.", "Nedlastingen var skadet. Ingenting er endret.", "Загруженный файл повреждён. Ничего не изменено.")
T(updRoom, "There is not enough free space on the console.", "Der er ikke plads nok på konsollen.", "Auf der Konsole ist nicht genug Speicherplatz frei.", "No hay suficiente espacio libre en la consola.", "Il n'y a pas assez d'espace libre sur la console.", "Det finns inte tillräckligt med ledigt utrymme på konsolen.", "Det er ikke nok ledig plass på konsollen.", "На консоли недостаточно свободного места.")
T(updLoader, "The console's ELF loader (port 9021) does not answer. Start it, and try again.", "Konsollens ELF-loader (port 9021) svarer ikke. Start den, og prøv igen.", "Der ELF-Loader der Konsole (Port 9021) antwortet nicht. Starte ihn und versuche es erneut.", "El cargador de ELF de la consola (puerto 9021) no responde. Inícialo y vuelve a intentarlo.", "Le chargeur ELF de la console (port 9021) ne répond pas. Lance-le et réessaie.", "Konsolens ELF-laddare (port 9021) svarar inte. Starta den och försök igen.", "Konsollens ELF-laster (port 9021) svarer ikke. Start den, og prøv igjen.", "Загрузчик ELF консоли (порт 9021) не отвечает. Запустите его и повторите попытку.")
T(updOther, "The update did not succeed. See /data/veyamux/installer.log.", "Opdateringen lykkedes ikke. Se /data/veyamux/installer.log.", "Das Update ist fehlgeschlagen. Siehe /data/veyamux/installer.log.", "La actualización no se completó. Consulta /data/veyamux/installer.log.", "La mise à jour a échoué. Voir /data/veyamux/installer.log.", "Uppdateringen lyckades inte. Se /data/veyamux/installer.log.", "Oppdateringen lyktes ikke. Se /data/veyamux/installer.log.", "Обновление не удалось. См. /data/veyamux/installer.log.")
T(frames, "Frame generation (test)", "Frame generation (test)", "Frame Generation (Test)", "Generación de fotogramas (prueba)", "Génération d'images (test)", "Bildgenerering (test)", "Bildegenerering (test)", "Генерация кадров (тест)")
T(framesOff, "The game starts as usual. VeyAmux does not touch it.", "Spillet starter som normalt. VeyAmux rører det ikke.", "Das Spiel startet wie gewohnt. VeyAmux rührt es nicht an.", "El juego se inicia como siempre. VeyAmux no lo toca.", "Le jeu démarre normalement. VeyAmux n'y touche pas.", "Spelet startar som vanligt. VeyAmux rör det inte.", "Spillet starter som vanlig. VeyAmux rører det ikke.", "Игра запускается как обычно. VeyAmux её не трогает.")
T(framesOn, "VeyAmux adds a picture between every two of the game's. Needs a 120 Hz screen. A test: the game or the console can crash, so save first.", "VeyAmux lægger et billede ind mellem hver to af spillets. Kræver en 120 Hz-skærm. En test: spillet eller konsollen kan gå ned, så gem først.", "VeyAmux fügt zwischen je zwei Bildern des Spiels eines ein. Braucht einen 120-Hz-Bildschirm. Ein Test: Spiel oder Konsole können abstürzen, also vorher speichern.", "VeyAmux añade una imagen entre cada dos del juego. Necesita una pantalla de 120 Hz. Es una prueba: el juego o la consola pueden fallar, así que guarda antes.", "VeyAmux ajoute une image entre deux images du jeu. Il faut un écran 120 Hz. C'est un test : le jeu ou la console peut planter, sauvegarde d'abord.", "VeyAmux lägger in en bild mellan varje två av spelets. Kräver en 120 Hz-skärm. Ett test: spelet eller konsolen kan krascha, så spara först.", "VeyAmux legger inn et bilde mellom hvert par av spillets. Krever en 120 Hz-skjerm. En test: spillet eller konsollen kan krasje, så lagre først.", "VeyAmux добавляет кадр между каждыми двумя кадрами игры. Нужен экран 120 Гц. Это тест: игра или консоль могут зависнуть, сначала сохранитесь.")
T(framesPs4, "Not for PS4 games yet: they show their picture in another way.", "Ikke til PS4-spil endnu: de viser deres billede på en anden måde.", "Noch nicht für PS4-Spiele: Sie zeigen ihr Bild auf andere Weise.", "Aún no para juegos de PS4: muestran su imagen de otra forma.", "Pas encore pour les jeux PS4 : ils affichent leur image autrement.", "Inte för PS4-spel än: de visar sin bild på ett annat sätt.", "Ikke for PS4-spill ennå: de viser bildet på en annen måte.", "Пока не для игр PS4: они выводят изображение иначе.")
T(leave, "Quit the game", "Afslut spillet", "Spiel beenden", "Salir del juego", "Quitter le jeu", "Avsluta spelet", "Avslutt spillet", "Выйти из игры")
T(saved, "Saved", "Gemt", "Gespeichert", "Guardado", "Sauvegardé", "Sparat", "Lagret", "Сохранено")
T(loaded, "Back at the saved place", "Tilbage ved det gemte sted", "Zurück am gespeicherten Punkt", "De vuelta al punto guardado", "Retour au point sauvegardé", "Tillbaka vid det sparade", "Tilbake ved det lagrede stedet", "Сохранение загружено")
T(failed, "That did not work", "Det lykkedes ikke", "Das hat nicht geklappt", "No ha funcionado", "Cela n'a pas fonctionné", "Det gick inte", "Det gikk ikke", "Не получилось")
T(cannotPlay, "The game could not be started", "Spillet kunne ikke startes", "Das Spiel konnte nicht gestartet werden", "No se pudo iniciar el juego", "Le jeu n'a pas pu être lancé", "Spelet kunde inte startas", "Spillet kunne ikke startes", "Не удалось запустить игру")
T(core3d, "This core needs OpenGL, which the PS5 does not have. Use one that draws with Vulkan.", "Denne kerne kræver OpenGL, som PS5 ikke har. Brug en, der tegner med Vulkan.", "Dieser Core braucht OpenGL, das die PS5 nicht hat. Nimm einen, der mit Vulkan zeichnet.",
  "Este núcleo necesita OpenGL, que la PS5 no tiene. Usa uno que dibuje con Vulkan.", "Ce cœur a besoin d'OpenGL, que la PS5 n'a pas. Utilisez-en un qui dessine avec Vulkan.", "Den här kärnan kräver OpenGL, som PS5 inte har. Använd en som ritar med Vulkan.",
  "Denne kjernen krever OpenGL, som PS5 ikke har. Bruk en som tegner med Vulkan.", "Этому ядру нужен OpenGL, которого на PS5 нет. Возьмите ядро, рисующее через Vulkan.")
T(gameEnded, "The game ended by itself", "Spillet sluttede af sig selv", "Das Spiel wurde von selbst beendet", "El juego terminó solo", "Le jeu s'est arrêté tout seul", "Spelet avslutades av sig självt", "Spillet avsluttet av seg selv", "Игра завершилась сама")
// Jellyfin and Plex
T(mediaAll, "All", "Alle", "Alle", "Todo", "Tout", "Alla", "Alle", "Все")
T(mediaRecent, "Recently added", "Nyligt tilføjet", "Kürzlich hinzugefügt", "Añadido recientemente", "Ajouts récents", "Nyligen tillagt", "Nylig lagt til", "Недавно добавленные")
T(mediaUnwatched, "Not watched yet", "Ikke set endnu", "Noch nicht gesehen", "Sin ver", "Pas encore vus", "Inte sedda än", "Ikke sett ennå", "Ещё не просмотренные")
T(mediaGenres, "Genres", "Genrer", "Genres", "Géneros", "Genres", "Genrer", "Sjangre", "Жанры")
T(mediaResume, "Continue watching", "Se videre", "Weiterschauen", "Seguir viendo", "Continuer à regarder", "Fortsätt titta", "Fortsett å se", "Продолжить просмотр")
T(mediaAdd, "Add another server", "Tilføj en server til", "Weiteren Server hinzufügen", "Añadir otro servidor", "Ajouter un autre serveur", "Lägg till en server till", "Legg til en server til", "Добавить ещё сервер")
T(mediaSignOut, "Sign out", "Log ud", "Abmelden", "Cerrar sesión", "Se déconnecter", "Logga ut", "Logg ut", "Выйти")
T(mediaAgain, "The server no longer knows VeyAmux. Sign out, and sign in again.", "Serveren kender ikke VeyAmux længere. Log ud, og log ind igen.", "Der Server kennt VeyAmux nicht mehr. Melde dich ab und wieder an.", "El servidor ya no reconoce VeyAmux. Cierra sesión y vuelve a entrar.",
  "Le serveur ne reconnaît plus VeyAmux. Déconnecte-toi, puis reconnecte-toi.", "Servern känner inte igen VeyAmux längre. Logga ut och in igen.", "Serveren kjenner ikke VeyAmux lenger. Logg ut og inn igjen.", "Сервер больше не узнаёт VeyAmux. Выйдите и войдите снова.")
T(mediaUnreachable, "The server does not answer", "Serveren svarer ikke", "Der Server antwortet nicht", "El servidor no responde", "Le serveur ne répond pas", "Servern svarar inte", "Serveren svarer ikke", "Сервер не отвечает")
T(mediaQuickOff, "Quick Connect is turned off on this server. Turn it on in Jellyfin's dashboard.", "Quick Connect er slået fra på serveren. Slå det til i Jellyfins kontrolpanel.", "Quick Connect ist auf diesem Server aus. Schalte es im Jellyfin-Dashboard ein.",
  "Quick Connect está desactivado en este servidor. Actívalo en el panel de Jellyfin.", "Quick Connect est désactivé sur ce serveur. Active-le dans le tableau de bord de Jellyfin.", "Quick Connect är avstängt på servern. Slå på det i Jellyfins kontrollpanel.",
  "Quick Connect er slått av på serveren. Slå det på i Jellyfins kontrollpanel.", "Quick Connect на этом сервере выключен. Включите его в панели Jellyfin.")
T(mediaFailed, "Signing in did not work", "Det lykkedes ikke at logge ind", "Die Anmeldung hat nicht geklappt", "No se pudo iniciar sesión", "La connexion a échoué", "Det gick inte att logga in", "Innloggingen lyktes ikke", "Войти не удалось")
T(mediaPlexAway, "plex.tv does not answer", "plex.tv svarer ikke", "plex.tv antwortet nicht", "plex.tv no responde", "plex.tv ne répond pas", "plex.tv svarar inte", "plex.tv svarer ikke", "plex.tv не отвечает")
T(mediaNoServers, "There is no Plex server on this account", "Der er ingen Plex-server på kontoen", "Zu diesem Konto gehört kein Plex-Server", "Esta cuenta no tiene ningún servidor Plex", "Ce compte n'a aucun serveur Plex", "Kontot har ingen Plex-server", "Kontoen har ingen Plex-server", "У этой учётной записи нет серверов Plex")
T(mediaCannot, "This cannot be played", "Dette kan ikke afspilles", "Das kann nicht abgespielt werden", "No se puede reproducir", "Lecture impossible", "Det här kan inte spelas", "Dette kan ikke spilles av", "Это нельзя воспроизвести")
T(mediaFind, "Choose your Jellyfin server", "Vælg din Jellyfin-server", "Wähle deinen Jellyfin-Server", "Elige tu servidor Jellyfin", "Choisis ton serveur Jellyfin", "Välj din Jellyfin-server", "Velg Jellyfin-serveren din", "Выберите сервер Jellyfin")
T(mediaSearching, "Looking for servers on your network …", "Leder efter servere på dit netværk …", "Server im Netzwerk werden gesucht …", "Buscando servidores en tu red…", "Recherche de serveurs sur ton réseau…", "Letar efter servrar i ditt nätverk …", "Leter etter servere på nettverket ditt …", "Поиск серверов в вашей сети…")
T(mediaNone, "No server was found by itself", "Ingen server blev fundet automatisk", "Kein Server wurde automatisch gefunden", "No se encontró ningún servidor automáticamente", "Aucun serveur trouvé automatiquement", "Ingen server hittades automatiskt", "Ingen server ble funnet automatisk", "Автоматически сервер не найден")
T(mediaType, "Type an address", "Skriv en adresse", "Adresse eingeben", "Escribir una dirección", "Saisir une adresse", "Skriv en adress", "Skriv en adresse", "Ввести адрес")
T(mediaTypeHow, "The server's address, such as 192.168.1.20", "Serverens adresse, fx 192.168.1.20", "Die Adresse des Servers, z. B. 192.168.1.20", "La dirección del servidor, p. ej. 192.168.1.20", "L'adresse du serveur, par ex. 192.168.1.20", "Serverns adress, t.ex. 192.168.1.20", "Serverens adresse, f.eks. 192.168.1.20", "Адрес сервера, например 192.168.1.20")
T(mediaQuickHow, "In Jellyfin on your phone or computer: open your profile, choose Quick Connect and type this code.", "I Jellyfin på din telefon eller computer: åbn din profil, vælg Quick Connect, og skriv koden.", "In Jellyfin auf Handy oder Computer: Profil öffnen, Quick Connect wählen und diesen Code eingeben.",
  "En Jellyfin, en tu móvil u ordenador: abre tu perfil, elige Quick Connect y escribe este código.", "Dans Jellyfin, sur ton téléphone ou ordinateur : ouvre ton profil, choisis Quick Connect et saisis ce code.", "I Jellyfin på mobilen eller datorn: öppna din profil, välj Quick Connect och skriv koden.",
  "I Jellyfin på telefonen eller datamaskinen: åpne profilen din, velg Quick Connect og skriv koden.", "В Jellyfin на телефоне или компьютере: откройте профиль, выберите Quick Connect и введите этот код.")
T(mediaPlexHow, "Open this page on your phone or computer, sign in to Plex and type the code.", "Åbn denne side på din telefon eller computer, log ind på Plex, og skriv koden.", "Öffne diese Seite auf Handy oder Computer, melde dich bei Plex an und gib den Code ein.",
  "Abre esta página en tu móvil u ordenador, entra en Plex y escribe el código.", "Ouvre cette page sur ton téléphone ou ordinateur, connecte-toi à Plex et saisis le code.", "Öppna sidan på mobilen eller datorn, logga in på Plex och skriv koden.",
  "Åpne denne siden på telefonen eller datamaskinen, logg inn på Plex og skriv koden.", "Откройте эту страницу на телефоне или компьютере, войдите в Plex и введите код.")
T(mediaEmpty, "There is nothing here", "Her er ikke noget", "Hier ist nichts", "Aquí no hay nada", "Il n'y a rien ici", "Här finns inget", "Her er det ingenting", "Здесь ничего нет")
T(mediaPlay, "Play", "Afspil", "Abspielen", "Reproducir", "Lire", "Spela", "Spill av", "Смотреть")
T(mediaGoOn, "Continue from", "Fortsæt fra", "Fortsetzen ab", "Continuar desde", "Reprendre à", "Fortsätt från", "Fortsett fra", "Продолжить с")
T(mediaStart, "From the beginning", "Fra begyndelsen", "Von Anfang an", "Desde el principio", "Depuis le début", "Från början", "Fra begynnelsen", "С начала")
T(filmWaiting, "Fetching the film …", "Henter filmen …", "Film wird geladen …", "Cargando la película…", "Chargement du film…", "Hämtar filmen …", "Henter filmen …", "Загрузка фильма…")
T(filmFailed, "This film could not be played", "Filmen kunne ikke afspilles", "Der Film konnte nicht abgespielt werden", "No se pudo reproducir la película", "Le film n'a pas pu être lu", "Filmen kunde inte spelas", "Filmen kunne ikke spilles av", "Не удалось воспроизвести фильм")
T(filmSound, "Sound", "Lyd", "Ton", "Audio", "Audio", "Ljud", "Lyd", "Звук")
T(filmText, "Subtitles", "Undertekster", "Untertitel", "Subtítulos", "Sous-titres", "Undertexter", "Undertekster", "Субтитры")
T(filmSkip, "Skip the intro", "Spring introen over", "Intro überspringen", "Saltar la intro", "Passer l'intro", "Hoppa över introt", "Hopp over introen", "Пропустить вступление")
T(filmNext, "Next episode", "Næste afsnit", "Nächste Folge", "Siguiente episodio", "Épisode suivant", "Nästa avsnitt", "Neste episode", "Следующая серия")
T(filmPause, "Pause", "Pause", "Pause", "Pausa", "Pause", "Paus", "Pause", "Пауза")
T(filmStop, "Stop", "Stop", "Beenden", "Detener", "Arrêter", "Stopp", "Stopp", "Остановить")
T(typeDelete, "Delete", "Slet", "Löschen", "Borrar", "Effacer", "Radera", "Slett", "Удалить")
T(typeDone, "Done", "Færdig", "Fertig", "Listo", "Terminé", "Klar", "Ferdig", "Готово")
T(mediaWait, "One moment …", "Et øjeblik …", "Einen Moment …", "Un momento…", "Un instant…", "Ett ögonblick …", "Et øyeblikk …", "Секунду…")
T(mediaHint, "These answered on your network", "Disse svarede på dit netværk", "Diese haben in deinem Netzwerk geantwortet", "Estos respondieron en tu red", "Ceux-ci ont répondu sur ton réseau", "De här svarade i ditt nätverk", "Disse svarte på nettverket ditt", "Эти серверы ответили в вашей сети")
T(framesHintOn, "Frame generation: on", "Frame generation: til", "Frame Generation: ein", "Generación de fotogramas: sí", "Génération d'images : oui", "Bildgenerering: på", "Bildegenerering: på", "Генерация кадров: вкл.")
T(framesHintOff, "Frame generation: off", "Frame generation: fra", "Frame Generation: aus", "Generación de fotogramas: no", "Génération d'images : non", "Bildgenerering: av", "Bildegenerering: av", "Генерация кадров: выкл.")
}  // namespace tr
#undef T

}  // namespace vey
