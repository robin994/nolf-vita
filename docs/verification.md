# Verifica di Misfortune in Morocco

Usare un profilo Vita3K separato con i dati GOTY generati da prepare-data.sh. La build verify e la build release hanno lo stesso identificativo NOLF10001. Installarle in profili distinti evita di sostituire il gioco manuale.

## Procedura

1. Eseguire `./test.sh` dalla radice dopo avere convertito i dati. Il test host produce quattro file `build/m01-*.inputs`. I test separati includono il fallimento per mancata protezione di Munroe, le porte chiuse a chiave, la gravità e la navigazione.
2. Eseguire `./build.sh verify`. Il valore predefinito è un aggiornamento per immagine. Per una verifica più rapida, `NOLF_VERIFY_STEPS=4 ./build.sh verify` esegue quattro aggiornamenti per immagine. Il passo di simulazione è fisso a 1/60 s. Non è una misura delle prestazioni.
3. Installare `build/verify/NOLF10001.vpk` nel profilo di test. Copiare gli input accanto a M01S01.lit nella cartella dati del profilo. Escludere walk.flag e tour.flag. Verificare che mission.log indichi nav=1 nelle quattro scene della 00.05.
4. Avviare il titolo una sola volta e conservare l’output completo di Vita3K. Il file verify.log riparte da zero all’inizio della prima scena. La quarta riga con evento `passed` indica la fine della prova.
5. Eseguire `python3 -B tests/check_replay.py /percorso/verify.log /percorso/vita3k.log`. Il programma controlla ordine, checkpoint, conteggio delle azioni, esiti degli obiettivi, errori GL registrati e segnalazioni di accesso non valido. Per input salvati altrove passare la loro cartella come terzo argomento.

## Limiti

Ogni record contiene due assi di movimento nel mondo, angoli di mira, salto, immersione, tiro, ricarica e interazione. Non contiene coordinate del giocatore, modifiche agli obiettivi o richieste di salto della scena. Il test host calcola percorso e mira. Sul dispositivo le azioni passano a mission::simulate e Collision::advance. La Croce di cambio scena viene richiesta solo dopo un esito positivo dello script.

La prova copre il codice ARM e la continuità del caricamento. Gli input sono a valle della conversione del pad. La mira può cambiare istantaneamente e la dispersione è quella della mira precisa. Restano da verificare sensibilità e difficoltà con il controller, finestre temporali a passo variabile, caricamento dopo un errore, stabilità su hardware e corrispondenza visiva completa con il PC. Le scene ripartono ciascuna con le dotazioni del prototipo.

## Comandi manuali in Vita3K

Nel profilo SDL usato per la 00.06, WASD controlla il movimento e IJKL la visuale. X corrisponde a Croce, E a R, Q a L, Z a Quadrato, V a Triangolo e C a Cerchio. In missione la freccia su cambia lo zoom fisso e quella giù sospende o riprende la simulazione. La freccia sinistra controlla l’immersione. Per il test senza aiuti lasciare disattivati gli indicatori della freccia destra e non passare all’esploratore.

Durante la difesa iniziale verificare che i cavi lascino visibili il balcone e il tetto, anche nel mirino. Il messaggio “Proceed to apartment 12 and await further orders” conferma il passaggio al successivo obiettivo. Verificare anche la quota dei piedi di Munroe sulla strada. Il test host verifica i punti del percorso e non può confermare da solo la posa renderizzata.

## Introduzione e briefing nella 00.08

Il test host genera anche build/t01-1.inputs e build/t01-2.inputs. Per verificarli copiare entrambi accanto a campaign.bin, creare intro.flag nella stessa directory del profilo isolato e avviare la build verify. Rimuovere intro.flag prima di verificare il Marocco. Il controllo seguente richiede le due uscite, il cambio di obiettivo dopo il briefing e la discesa in ascensore.

```sh
python3 -B tests/check_replay.py --intro percorso/verify.log percorso/vita3k.log build
```
