# -*- coding: utf-8 -*-
"""TEEpy Blobs - alle Texte des Spiels in 12 Sprachen.

tools/make_assets.py erzeugt daraus source/lang_gen.h (Tabelle g_str[Sprache][Text]) und nimmt jedes vorkommende
Zeichen in die Schrift auf. Reihenfolge der Sprachen = Index im Spielstand (0 Deutsch und 1 Englisch wie in Version 1).
Platzhalter (%s, %d) muessen in jeder Sprache in derselben Reihenfolge stehen.
"""

LANGS = ["de", "en", "es", "fr", "it", "pt", "pl", "tr", "nl", "sv", "ru", "uk"]
LANG_NAMES = ["Deutsch", "English", "Español", "Français", "Italiano", "Português", "Polski", "Türkçe", "Nederlands",
              "Svenska", "Русский", "Українська"]
# Tausender-Trennzeichen je Sprache
LANG_SEP = [".", ",", ".", " ", ".", ".", " ", ".", ".", " ", " ", " "]

#            de, en, es, fr, it, pt, pl, tr, nl, sv, ru, uk
S = {}

S["POINTS_FMT"] = ["%s Punkte", "%s points", "%s puntos", "%s points", "%s punti", "%s pontos", "%s pkt", "%s puan",
                   "%s punten", "%s poäng", "%s очков", "%s очок"]
S["POINTS_IN_TIME"] = ["%s Punkte\nin %d Sekunden", "%s points\nin %d seconds", "%s puntos\nen %d segundos",
                       "%s points\nen %d secondes", "%s punti\nin %d secondi", "%s pontos\nem %d segundos",
                       "%s pkt\nw %d sekund", "%s puan\n(%d saniye)", "%s punten\nin %d seconden",
                       "%s poäng\npå %d sekunder", "%s очков\nза %d секунд", "%s очок\nза %d секунд"]
S["WARNING"] = ["ACHTUNG!", "WARNING!", "¡CUIDADO!", "ATTENTION !", "ATTENZIONE!", "ATENÇÃO!", "UWAGA!", "DİKKAT!",
                "LET OP!", "VARNING!", "ВНИМАНИЕ!", "УВАГА!"]
S["ON"] = ["An", "On", "Sí", "Oui", "Sì", "Sim", "Wł.", "Açık", "Aan", "På", "Вкл.", "Увімк."]
S["OFF"] = ["Aus", "Off", "No", "Non", "No", "Não", "Wył.", "Kapalı", "Uit", "Av", "Выкл.", "Вимк."]
S["HELP"] = ["Anleitung", "How to Play", "Cómo jugar", "Comment jouer", "Come si gioca", "Como jogar", "Jak grać",
             "Nasıl oynanır", "Speluitleg", "Så spelar du", "Как играть", "Як грати"]
S["SELECT"] = ["Auswählen", "Select", "Elegir", "Choisir", "Scegli", "Escolher", "Wybierz", "Seç", "Kiezen", "Välj",
               "Выбрать", "Вибрати"]
S["QUAKE"] = ["Beben", "Quake", "Terremoto", "Séisme", "Terremoto", "Terremoto", "Wstrząs", "Deprem", "Beving", "Skalv",
              "Тряска", "Трус"]
S["QUAKE_HELP"] = ["Beben: alle Kugeln werden durchgeschüttelt", "Quake: shakes all blobs up",
                   "Terremoto: sacude todas las bolas", "Séisme : secoue toutes les boules",
                   "Terremoto: scuote tutte le palline", "Terremoto: sacode todas as bolas",
                   "Wstrząs: potrząsa wszystkimi kulkami", "Deprem: tüm topları sarsar",
                   "Beving: schudt alle ballen door elkaar", "Skalv: skakar om alla bollar",
                   "Тряска: встряхивает все шарики", "Трус: струшує всі кульки"]
S["QUIT"] = ["Beenden", "Quit", "Salir", "Quitter", "Esci", "Sair", "Wyjdź", "Çıkış", "Afsluiten", "Avsluta", "Выход",
             "Вихід"]
S["STAGE_BEST"] = ["Bestwert: %s", "Best: %s", "Mejor: %s", "Meilleur : %s", "Migliore: %s", "Melhor: %s",
                   "Najlepszy: %s", "En iyi: %s", "Beste: %s", "Bäst: %s", "Лучший: %s", "Найкращий: %s"]
S["SHAKE"] = ["Bildschirmwackeln", "Screen shake", "Vibración de pantalla", "Tremblement d'écran", "Scossa dello schermo",
              "Tremor da tela", "Drganie ekranu", "Ekran sarsıntısı", "Scherm schudden", "Skakande skärm", "Тряска экрана",
              "Трясіння екрана"]
S["ZAP"] = ["Blitz", "Zap", "Rayo", "Éclair", "Fulmine", "Raio", "Piorun", "Şimşek", "Bliksem", "Blixt", "Молния",
            "Блискавка"]
S["ZAP_HELP"] = ["Blitz: die zwei kleinsten Sorten verschwinden", "Zap: removes the two smallest kinds",
                 "Rayo: elimina los dos tipos más pequeños", "Éclair : supprime les deux plus petites sortes",
                 "Fulmine: elimina i due tipi più piccoli", "Raio: remove os dois tipos menores",
                 "Piorun: usuwa dwa najmniejsze rodzaje", "Şimşek: en küçük iki türü yok eder",
                 "Bliksem: de twee kleinste soorten verdwijnen", "Blixt: tar bort de två minsta sorterna",
                 "Молния: убирает два самых мелких вида", "Блискавка: прибирає два найменші види"]
S["EVOLUTION"] = ["ENTWICKLUNG", "EVOLUTION", "EVOLUCIÓN", "ÉVOLUTION", "EVOLUZIONE", "EVOLUÇÃO", "EWOLUCJA", "EVRİM",
                  "EVOLUTIE", "UTVECKLING", "ЭВОЛЮЦИЯ", "ЕВОЛЮЦІЯ"]
S["SFX"] = ["Effekte", "Sound effects", "Efectos", "Effets sonores", "Effetti", "Efeitos", "Efekty", "Efektler",
            "Effecten", "Ljudeffekter", "Эффекты", "Ефекти"]
S["SETTINGS"] = ["Einstellungen", "Settings", "Ajustes", "Réglages", "Impostazioni", "Configurações", "Ustawienia",
                 "Ayarlar", "Instellingen", "Inställningar", "Настройки", "Налаштування"]
S["ENDLESS"] = ["Endlos spielen", "Endless", "Modo infinito", "Mode infini", "Modalità infinita", "Modo infinito",
                "Tryb bez końca", "Sonsuz mod", "Eindeloos", "Oändligt", "Бесконечный режим", "Нескінченний режим"]
S["REACH"] = ["Erreiche:", "Reach:", "Consigue:", "Atteins :", "Raggiungi:", "Alcance:", "Osiągnij:", "Hedef:", "Bereik:",
              "Nå:", "Достигни:", "Досягни:"]
S["DROP"] = ["Fallen lassen", "Drop", "Soltar", "Lâcher", "Lascia cadere", "Soltar", "Upuść", "Bırak", "Loslaten",
             "Släpp", "Бросить", "Кинути"]
S["CONTINUE_FMT"] = ["Fortsetzen (%s)", "Continue (%s)", "Continuar (%s)", "Continuer (%s)", "Continua (%s)",
                     "Continuar (%s)", "Kontynuuj (%s)", "Devam et (%s)", "Doorgaan (%s)", "Fortsätt (%s)",
                     "Продолжить (%s)", "Продовжити (%s)"]
S["CLEARED"] = ["Geschafft!", "Cleared!", "¡Superado!", "Réussi !", "Superato!", "Concluído!", "Ukończone!", "Başardın!",
                "Gehaald!", "Klarat!", "Пройдено!", "Пройдено!"]
S["SAVED"] = ["Gespeichert", "Saved", "Guardado", "Sauvegardé", "Salvato", "Salvo", "Zapisano", "Kaydedildi",
              "Opgeslagen", "Sparat", "Сохранено", "Збережено"]
S["BIG_POWERUPS"] = ["Große Kugeln bringen\nneue Power-ups!", "Big blobs earn\nnew power-ups!",
                     "¡Las bolas grandes dan\nnuevos potenciadores!", "Les grosses boules\ndonnent des bonus !",
                     "Le palline grandi danno\nnuovi potenziamenti!", "Bolas grandes dão\nnovos power-ups!",
                     "Duże kulki dają\nnowe wzmocnienia!", "Büyük toplar yeni\ngüçlendirme verir!",
                     "Grote ballen geven\nnieuwe power-ups!", "Stora bollar ger\nnya power-ups!",
                     "Большие шарики дают\nновые усиления!", "Великі кульки дають\nнові підсилення!"]
S["BIGGEST"] = ["Größte Kugel:", "Biggest blob:", "Bola más grande:", "Plus grosse boule :", "Pallina più grande:",
                "Maior bola:", "Największa kulka:", "En büyük top:", "Grootste bal:", "Största bollen:",
                "Самый большой шарик:", "Найбільша кулька:"]
S["MAIN_MENU"] = ["Hauptmenü", "Main menu", "Menú principal", "Menu principal", "Menu principale", "Menu principal",
                  "Menu główne", "Ana menü", "Hoofdmenu", "Huvudmeny", "Главное меню", "Головне меню"]
S["COMBO_FMT"] = ["KOMBO x%d", "COMBO x%d", "COMBO x%d", "COMBO x%d", "COMBO x%d", "COMBO x%d", "KOMBO x%d",
                  "KOMBO x%d", "COMBO x%d", "KOMBO x%d", "КОМБО x%d", "КОМБО x%d"]
S["COMBO_POP"] = ["KOMBO x%d!", "COMBO x%d!", "¡COMBO x%d!", "COMBO x%d !", "COMBO x%d!", "COMBO x%d!", "KOMBO x%d!",
                  "KOMBO x%d!", "COMBO x%d!", "KOMBO x%d!", "КОМБО x%d!", "КОМБО x%d!"]
S["NO_SAVE"] = ["Kein Spielstand gefunden", "No saved game found", "No hay partida guardada", "Aucune partie sauvegardée",
                "Nessuna partita salvata", "Nenhum jogo salvo", "Brak zapisanej gry", "Kayıtlı oyun yok",
                "Geen opgeslagen spel", "Inget sparat spel", "Нет сохранённой игры", "Немає збереженої гри"]
S["DROPS_LEFT"] = ["Kugeln: %d", "Drops: %d", "Bolas: %d", "Boules : %d", "Palline: %d", "Bolas: %d", "Kulki: %d",
                   "Top: %d", "Ballen: %d", "Bollar: %d", "Шарики: %d", "Кульки: %d"]
S["LEVEL_SELECT"] = ["Level-Auswahl", "Level select", "Elegir nivel", "Choix du niveau", "Scegli livello",
                     "Escolher nível", "Wybór poziomu", "Seviye seç", "Level kiezen", "Välj nivå", "Выбор уровня",
                     "Вибір рівня"]
S["LEVEL_MODE"] = ["Level-Modus", "Level Mode", "Modo niveles", "Mode niveaux", "Modalità livelli", "Modo níveis",
                   "Tryb poziomów", "Seviye modu", "Levelmodus", "Nivåläge", "Режим уровней", "Режим рівнів"]
S["WITH_DROPS"] = ["Mit %d Kugeln:", "With %d drops:", "Con %d bolas:", "Avec %d boules :", "Con %d palline:",
                   "Com %d bolas:", "Mając %d kulek:", "%d topla:", "Met %d ballen:", "Med %d bollar:",
                   "За %d шариков:", "За %d кульок:"]
S["MUSIC"] = ["Musik", "Music", "Música", "Musique", "Musica", "Música", "Muzyka", "Müzik", "Muziek", "Musik", "Музыка",
              "Музика"]
S["NEW_RECORD"] = ["NEUER REKORD!", "NEW RECORD!", "¡NUEVO RÉCORD!", "NOUVEAU RECORD !", "NUOVO RECORD!",
                   "NOVO RECORDE!", "NOWY REKORD!", "YENİ REKOR!", "NIEUW RECORD!", "NYTT REKORD!", "НОВЫЙ РЕКОРД!",
                   "НОВИЙ РЕКОРД!"]
S["RESTART"] = ["Neu starten", "Restart", "Reiniciar", "Recommencer", "Ricomincia", "Reiniciar", "Od nowa",
                "Yeniden başla", "Opnieuw", "Börja om", "Заново", "Заново"]
S["NEW_ENDLESS"] = ["Neues Endlos-Spiel", "New endless game", "Nueva partida infinita", "Nouvelle partie infinie",
                    "Nuova partita infinita", "Novo jogo infinito", "Nowa gra bez końca", "Yeni sonsuz oyun",
                    "Nieuw eindeloos spel", "Nytt oändligt spel", "Новая бесконечная игра", "Нова нескінченна гра"]
S["NOT_CLEARED"] = ["Nicht geschafft", "Not cleared", "No superado", "Échoué", "Non superato", "Não concluído",
                    "Nieukończone", "Başaramadın", "Niet gehaald", "Inte klarat", "Не пройдено", "Не пройдено"]
S["PLAY_AGAIN"] = ["Nochmal", "Play again", "Jugar otra vez", "Rejouer", "Gioca ancora", "Jogar de novo",
                   "Zagraj ponownie", "Tekrar oyna", "Nog een keer", "Spela igen", "Ещё раз", "Ще раз"]
S["RETRY"] = ["Nochmal", "Retry", "Reintentar", "Réessayer", "Riprova", "Tentar de novo", "Spróbuj ponownie",
              "Tekrar dene", "Opnieuw proberen", "Försök igen", "Повторить", "Повторити"]
S["NEXT"] = ["NÄCHSTE", "NEXT", "SIGUIENTE", "SUIVANTE", "PROSSIMA", "PRÓXIMA", "NASTĘPNA", "SIRADAKİ", "VOLGENDE",
             "NÄSTA", "СЛЕДУЮЩИЙ", "НАСТУПНА"]
S["NEXT_LEVEL"] = ["Nächstes Level", "Next level", "Siguiente nivel", "Niveau suivant", "Livello successivo",
                   "Próximo nível", "Następny poziom", "Sonraki seviye", "Volgend level", "Nästa nivå",
                   "Следующий уровень", "Наступний рівень"]
S["SCORE"] = ["PUNKTE", "SCORE", "PUNTOS", "SCORE", "PUNTI", "PONTOS", "WYNIK", "PUAN", "SCORE", "POÄNG", "ОЧКИ", "ОЧКИ"]
S["BEST_FMT"] = ["Rekord: %s", "Best: %s", "Récord: %s", "Record : %s", "Record: %s", "Recorde: %s", "Rekord: %s",
                 "Rekor: %s", "Record: %s", "Rekord: %s", "Рекорд: %s", "Рекорд: %s"]
S["SURE"] = ["Sicher? Nochmal X", "Sure? Press X again", "¿Seguro? Pulsa X otra vez", "Sûr ? Appuie encore sur X",
             "Sicuro? Premi di nuovo X", "Certeza? Aperte X de novo", "Na pewno? Naciśnij X ponownie",
             "Emin misin? Tekrar X'e bas", "Zeker? Druk nog eens op X", "Säker? Tryck X igen",
             "Точно? Нажми X ещё раз", "Точно? Натисни X ще раз"]
S["SAVE_QUIT"] = ["Speichern & Beenden", "Save & Quit", "Guardar y salir", "Sauvegarder et quitter", "Salva ed esci",
                  "Salvar e sair", "Zapisz i wyjdź", "Kaydet ve çık", "Opslaan en stoppen", "Spara och avsluta",
                  "Сохранить и выйти", "Зберегти й вийти"]
S["GAME_OVER"] = ["Spiel vorbei", "Game over", "Fin del juego", "Partie terminée", "Partita finita", "Fim de jogo",
                  "Koniec gry", "Oyun bitti", "Game over", "Spelet är slut", "Игра окончена", "Гру закінчено"]
S["PLAY"] = ["Spielen", "Play", "Jugar", "Jouer", "Gioca", "Jogar", "Graj", "Oyna", "Spelen", "Spela", "Играть", "Грати"]
S["SAVE_DAMAGED"] = ["Spielstand beschädigt", "Saved game damaged", "Partida guardada dañada", "Sauvegarde endommagée",
                     "Salvataggio danneggiato", "Jogo salvo danificado", "Zapis gry uszkodzony", "Kayıt bozuk",
                     "Opgeslagen spel beschadigd", "Sparat spel skadat", "Сохранение повреждено",
                     "Збереження пошкоджено"]
S["GAME_LOADED"] = ["Spielstand geladen", "Game loaded", "Partida cargada", "Partie chargée", "Partita caricata",
                    "Jogo carregado", "Gra wczytana", "Oyun yüklendi", "Spel geladen", "Spelet laddat",
                    "Игра загружена", "Гру завантажено"]
S["RESET_PROGRESS"] = ["Spielstand löschen", "Reset progress", "Borrar progreso", "Effacer la progression",
                       "Cancella progressi", "Apagar progresso", "Usuń postęp", "İlerlemeyi sil", "Voortgang wissen",
                       "Radera framsteg", "Сбросить прогресс", "Скинути прогрес"]
S["LANGUAGE"] = ["Sprache", "Language", "Idioma", "Langue", "Lingua", "Idioma", "Język", "Dil", "Taal", "Språk", "Язык",
                 "Мова"]
S["SWAP"] = ["Tauschen", "Swap", "Cambiar", "Échanger", "Scambia", "Trocar", "Zamień", "Değiştir", "Wisselen", "Byt",
             "Обмен", "Обмін"]
S["SWAP_HELP"] = ["Tauschen: aktuelle und nächste Kugel wechseln", "Swap: exchange current and next blob",
                  "Cambiar: intercambia la bola actual y la siguiente",
                  "Échanger : inverse la boule actuelle et la suivante",
                  "Scambia: inverti la pallina attuale e la prossima", "Trocar: troca a bola atual pela próxima",
                  "Zamień: zamienia obecną i następną kulkę", "Değiştir: şimdiki ve sıradaki topu değiştirir",
                  "Wisselen: huidige en volgende bal verwisselen", "Byt: byter nuvarande och nästa boll",
                  "Обмен: меняет текущий и следующий шарик", "Обмін: міняє поточну й наступну кульку"]
S["TAGLINE"] = ["Verschmelze die leuchtenden Kugeln!", "Merge the glowing blobs!", "¡Fusiona las bolas brillantes!",
                "Fusionne les boules lumineuses !", "Unisci le palline luminose!", "Junte as bolas brilhantes!",
                "Łącz świecące kulki!", "Parlayan topları birleştir!", "Laat de gloeiende ballen samensmelten!",
                "Slå ihop de lysande bollarna!", "Сливай светящиеся шарики!", "Зливай сяючі кульки!"]
S["TRY_AGAIN"] = ["Versuch es nochmal!", "Give it another try!", "¡Inténtalo de nuevo!", "Essaie encore !",
                  "Riprova ancora!", "Tente outra vez!", "Spróbuj jeszcze raz!", "Bir daha dene!",
                  "Probeer het nog eens!", "Försök igen!", "Попробуй ещё раз!", "Спробуй ще раз!"]
S["VIBRATION"] = ["Vibration", "Vibration", "Vibración", "Vibration", "Vibrazione", "Vibração", "Wibracje", "Titreşim",
                  "Trillen", "Vibration", "Вибрация", "Вібрація"]
S["RESUME"] = ["Weiter", "Resume", "Continuar", "Reprendre", "Riprendi", "Continuar", "Wznów", "Devam", "Verder",
               "Fortsätt", "Продолжить", "Продовжити"]
S["GO_ON"] = ["Weiter", "Continue", "Continuar", "Continuer", "Continua", "Continuar", "Dalej", "Devam", "Verder",
             "Fortsätt", "Далее", "Далі"]
S["X_CONTINUE"] = ["X: Fortsetzen", "X: Continue", "X: Continuar", "X : Continuer", "X: Continua", "X: Continuar",
                   "X: Kontynuuj", "X: Devam et", "X: Doorgaan", "X: Fortsätt", "X: Продолжить", "X: Продовжити"]
S["TIME_FMT"] = ["Zeit: %d s", "Time: %d s", "Tiempo: %d s", "Temps : %d s", "Tempo: %d s", "Tempo: %d s",
                 "Czas: %d s", "Süre: %d sn", "Tijd: %d s", "Tid: %d s", "Время: %d с", "Час: %d с"]
S["AIM"] = ["Zielen", "Aim", "Apuntar", "Viser", "Mira", "Mirar", "Celuj", "Nişan al", "Richten", "Sikta", "Прицел",
            "Приціл"]
S["BACK"] = ["Zurück", "Back", "Atrás", "Retour", "Indietro", "Voltar", "Wstecz", "Geri", "Terug", "Tillbaka", "Назад",
             "Назад"]
S["CHANGE"] = ["Ändern", "Change", "Cambiar", "Modifier", "Cambia", "Alterar", "Zmień", "Değiştir", "Wijzigen", "Ändra",
               "Изменить", "Змінити"]
S["PAUSE"] = ["Pause", "Pause", "Pausa", "Pause", "Pausa", "Pausa", "Pauza", "Duraklat", "Pauze", "Paus", "Пауза",
              "Пауза"]
S["HELP1"] = [
    "Lass die Kugeln in den Becher fallen. Zwei gleiche Kugeln, die sich\nberühren, verschmelzen zur nächsten Stufe und bringen Punkte.",
    "Drop the blobs into the cup. Two equal blobs that touch merge\ninto the next stage and score points.",
    "Suelta las bolas en el vaso. Dos bolas iguales que se tocan\nse fusionan en la siguiente etapa y dan puntos.",
    "Lâche les boules dans le gobelet. Deux boules identiques qui se\ntouchent fusionnent en l'étape suivante et rapportent des points.",
    "Lascia cadere le palline nel bicchiere. Due palline uguali che si\ntoccano si fondono nella fase successiva e danno punti.",
    "Solte as bolas no copo. Duas bolas iguais que se tocam\nse fundem na próxima etapa e dão pontos.",
    "Upuszczaj kulki do kubka. Dwie takie same kulki, które się\nzetkną, łączą się w następny etap i dają punkty.",
    "Topları bardağa bırak. Birbirine değen iki aynı top\nbir sonraki aşamaya birleşir ve puan kazandırır.",
    "Laat de ballen in de beker vallen. Twee gelijke ballen die elkaar\nraken, smelten samen tot de volgende fase en leveren punten op.",
    "Släpp bollarna i bägaren. Två likadana bollar som nuddar\nvarandra smälter ihop till nästa steg och ger poäng.",
    "Бросай шарики в стакан. Два одинаковых шарика, коснувшись\nдруг друга, сливаются в следующий и приносят очки.",
    "Кидай кульки в склянку. Дві однакові кульки, торкнувшись\nодна одної, зливаються в наступну й дають очки."]
S["HELP2"] = [
    "Zwei Regenbogen ergeben einen MEGA-Knall. Liegt eine Kugel zu lange\nüber der roten Linie, ist das Spiel vorbei.",
    "Two rainbows make a MEGA blast. If a blob stays above the red line\nfor too long, the game is over.",
    "Dos arcoíris provocan una MEGA explosión. Si una bola queda\ndemasiado tiempo sobre la línea roja, se acaba el juego.",
    "Deux arcs-en-ciel font une MÉGA explosion. Si une boule reste trop\nlongtemps au-dessus de la ligne rouge, la partie est finie.",
    "Due arcobaleni fanno un'esplosione MEGA. Se una pallina resta troppo\na lungo sopra la linea rossa, la partita è finita.",
    "Dois arco-íris causam uma MEGA explosão. Se uma bola ficar muito\ntempo acima da linha vermelha, o jogo acaba.",
    "Dwie tęcze dają MEGA wybuch. Jeśli kulka zbyt długo leży\nnad czerwoną linią, gra się kończy.",
    "İki gökkuşağı MEGA patlama yapar. Bir top kırmızı çizginin\nüstünde çok uzun kalırsa oyun biter.",
    "Twee regenbogen geven een MEGA-knal. Blijft een bal te lang\nboven de rode lijn liggen, dan is het spel voorbij.",
    "Två regnbågar ger en MEGA-smäll. Ligger en boll för länge\növer den röda linjen är spelet slut.",
    "Две радуги дают МЕГА-взрыв. Если шарик слишком долго лежит\nвыше красной линии, игра окончена.",
    "Дві веселки дають МЕГА-вибух. Якщо кулька надто довго лежить\nвище червоної лінії, гру закінчено."]
S["DIFFICULTY"] = ["Schwierigkeit", "Difficulty", "Dificultad", "Difficulté", "Difficoltà", "Dificuldade",
                   "Poziom trudności", "Zorluk", "Moeilijkheid", "Svårighet", "Сложность", "Складність"]
S["MODE_NORMAL"] = ["Normal", "Normal", "Normal", "Normal", "Normale", "Normal", "Normalny", "Normal", "Normaal",
                    "Normal", "Нормально", "Нормально"]
S["MODE_EASY"] = ["Leicht", "Easy", "Fácil", "Facile", "Facile", "Fácil", "Łatwy", "Kolay", "Makkelijk", "Lätt", "Легко",
                  "Легко"]
S["MODE_NARROW"] = ["Eng", "Narrow", "Estrecho", "Étroit", "Stretto", "Estreito", "Wąski", "Dar", "Smal", "Smal",
                    "Узко", "Вузько"]
S["MODE_NOLIMIT"] = ["Ohne Limit", "No Limit", "Sin límite", "Sans limite", "Senza limiti", "Sem limite", "Bez limitu",
                     "Sınırsız", "Zonder limiet", "Utan gräns", "Без предела", "Без меж"]
S["DESC_NORMAL"] = ["Der klassische\nBecher", "The classic\ncup", "El vaso\nclásico", "Le gobelet\nclassique",
                    "Il bicchiere\nclassico", "O copo\nclássico", "Klasyczny\nkubek", "Klasik\nbardak",
                    "De klassieke\nbeker", "Den klassiska\nbägaren", "Классический\nстакан", "Класична\nсклянка"]
S["DESC_EASY"] = ["Breiter Becher,\nkleinere Kugeln", "Wide cup,\nsmaller blobs", "Vaso ancho,\nbolas más pequeñas",
                  "Gobelet large,\nboules plus petites", "Bicchiere largo,\npalline più piccole",
                  "Copo largo,\nbolas menores", "Szeroki kubek,\nmniejsze kulki", "Geniş bardak,\ndaha küçük toplar",
                  "Brede beker,\nkleinere ballen", "Bred bägare,\nmindre bollar", "Широкий стакан,\nшарики поменьше",
                  "Широка склянка,\nменші кульки"]
S["DESC_NARROW"] = ["Schmal und niedrig –\nnur für Profis", "Narrow and low –\nfor pros only",
                    "Estrecho y bajo:\nsolo para expertos", "Étroit et bas :\npour les pros",
                    "Stretto e basso:\nsolo per esperti", "Estreito e baixo:\nsó para profissionais",
                    "Wąski i niski –\ntylko dla zawodowców", "Dar ve alçak –\nsadece ustalar için",
                    "Smal en laag –\nalleen voor pro's", "Smal och låg –\nbara för proffs",
                    "Узкий и низкий —\nтолько для профи", "Вузька й низька —\nлише для профі"]
S["DESC_NOLIMIT"] = ["Keine rote Linie:\nbau bis ganz nach oben!\nVerloren erst, wenn\neine Kugel rausfällt.",
                     "No red line:\nbuild all the way up!\nYou only lose when\na blob falls out.",
                     "Sin línea roja:\n¡construye hasta arriba!\nSolo pierdes si\nuna bola se cae.",
                     "Pas de ligne rouge :\nconstruis jusqu'en haut !\nTu perds seulement si\nune boule tombe.",
                     "Niente linea rossa:\ncostruisci fino in cima!\nPerdi solo se\nuna pallina cade fuori.",
                     "Sem linha vermelha:\nconstrua até o topo!\nSó perde quando\numa bola cai fora.",
                     "Bez czerwonej linii:\nbuduj aż do góry!\nPrzegrywasz, gdy\nkulka wypadnie.",
                     "Kırmızı çizgi yok:\nen tepeye kadar kur!\nSadece bir top\ndüşerse kaybedersin.",
                     "Geen rode lijn:\nbouw tot helemaal boven!\nJe verliest pas als\ner een bal uitvalt.",
                     "Ingen röd linje:\nbygg ända upp!\nDu förlorar först när\nen boll ramlar ut.",
                     "Нет красной линии:\nстрой до самого верха!\nПроигрыш — только если\nшарик выпадет.",
                     "Немає червоної лінії:\nбудуй до самого верху!\nПрограш — лише коли\nкулька випаде."]
S["FELL_OUT"] = ["Eine Kugel ist rausgefallen!", "A blob fell out!", "¡Se cayó una bola!", "Une boule est tombée !",
                 "Una pallina è caduta!", "Uma bola caiu!", "Kulka wypadła!", "Bir top düştü!",
                 "Er is een bal uitgevallen!", "En boll ramlade ut!", "Шарик выпал!", "Кулька випала!"]
S["MORE_FROM"] = ["Mehr von TheErsysEnding", "More from TheErsysEnding", "Más de TheErsysEnding",
                  "Plus de TheErsysEnding", "Altro da TheErsysEnding", "Mais de TheErsysEnding",
                  "Więcej od TheErsysEnding", "TheErsysEnding'den daha fazlası", "Meer van TheErsysEnding",
                  "Mer från TheErsysEnding", "Больше от TheErsysEnding", "Більше від TheErsysEnding"]
S["SUPPORT"] = ["Unterstütze das Spiel", "Support the game", "Apoya el juego", "Soutiens le jeu", "Sostieni il gioco",
                "Apoie o jogo", "Wesprzyj grę", "Oyunu destekle", "Steun het spel", "Stöd spelet", "Поддержи игру",
                "Підтримай гру"]
S["SCAN"] = ["Mit dem Handy scannen", "Scan with your phone", "Escanea con el móvil", "Scanne avec ton téléphone",
             "Scansiona con il telefono", "Escaneie com o celular", "Zeskanuj telefonem", "Telefonla tara",
             "Scan met je telefoon", "Skanna med mobilen", "Отсканируй телефоном", "Відскануй телефоном"]
S["FREE_GAME"] = ["Kostenlos und Open Source", "Free and open source", "Gratis y de código abierto",
                  "Gratuit et open source", "Gratis e open source", "Grátis e de código aberto",
                  "Darmowa i open source", "Ücretsiz ve açık kaynak", "Gratis en open source",
                  "Gratis och öppen källkod", "Бесплатно и с открытым кодом", "Безкоштовно й з відкритим кодом"]
S["STAGE_0"] = ["Erste Tropfen", "First Drops", "Primeras gotas", "Premières gouttes", "Prime gocce", "Primeiras gotas",
                "Pierwsze krople", "İlk damlalar", "Eerste druppels", "Första dropparna", "Первые капли",
                "Перші краплі"]
S["STAGE_1"] = ["Punktejagd", "Point Hunt", "Caza de puntos", "Chasse aux points", "Caccia ai punti", "Caça aos pontos",
                "Polowanie na punkty", "Puan avı", "Puntenjacht", "Poängjakt", "Охота за очками", "Полювання на очки"]
S["STAGE_2"] = ["Schmaler Becher", "Narrow Cup", "Vaso estrecho", "Gobelet étroit", "Bicchiere stretto",
                "Copo estreito", "Wąski kubek", "Dar bardak", "Smalle beker", "Smal bägare", "Узкий стакан",
                "Вузька склянка"]
S["STAGE_3"] = ["Mondschwerkraft", "Moon Gravity", "Gravedad lunar", "Gravité lunaire", "Gravità lunare",
                "Gravidade lunar", "Grawitacja Księżyca", "Ay yerçekimi", "Maanzwaartekracht", "Måntyngdkraft",
                "Лунная гравитация", "Місячна гравітація"]
S["STAGE_4"] = ["Breite Schale", "Wide Bowl", "Cuenco ancho", "Large bol", "Ciotola larga", "Tigela larga",
                "Szeroka misa", "Geniş kâse", "Brede schaal", "Bred skål", "Широкая чаша", "Широка чаша"]
S["STAGE_5"] = ["Hindernisse", "Bumpers", "Obstáculos", "Obstacles", "Ostacoli", "Obstáculos", "Przeszkody", "Engeller",
                "Obstakels", "Hinder", "Препятствия", "Перешкоди"]
S["STAGE_6"] = ["Zeitdruck", "Rush Hour", "Contrarreloj", "Contre la montre", "Contro il tempo", "Contra o tempo",
                "Wyścig z czasem", "Zamana karşı", "Tegen de klok", "Mot klockan", "На время", "Наввипередки з часом"]
S["STAGE_7"] = ["Schiefe Welt", "Tilted World", "Mundo inclinado", "Monde penché", "Mondo storto", "Mundo inclinado",
                "Krzywy świat", "Eğik dünya", "Scheve wereld", "Lutande värld", "Кривой мир", "Кривий світ"]
S["STAGE_8"] = ["Sparsam", "Thrifty", "Ahorrador", "Économe", "Parsimonia", "Econômico", "Oszczędnie", "Tutumlu",
                "Zuinig", "Sparsam", "Экономно", "Ощадливо"]
S["STAGE_9"] = ["Regenbogen", "Rainbow", "Arcoíris", "Arc-en-ciel", "Arcobaleno", "Arco-íris", "Tęcza", "Gökkuşağı",
                "Regenboog", "Regnbåge", "Радуга", "Веселка"]


def check():
    import re
    for k, v in S.items():
        assert len(v) == len(LANGS), (k, len(v))
        want = re.findall(r"%[sd]", v[0])
        for i, t in enumerate(v):
            got = re.findall(r"%[sd]", t)
            assert got == want, (k, LANGS[i], t)
    return True


if __name__ == "__main__":
    check()
    print(len(S), "Texte x", len(LANGS), "Sprachen ok")
