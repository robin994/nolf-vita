# NOLF 1 per PS Vita

La build 00.02 avvia un prototipo di *Misfortune in Morocco* a 960×544 con vitaGL. Include quattro scene con una sequenza assistita di combattimenti e obiettivi e un esploratore delle 61 mappe GOTY. Il port del runtime PC è parziale.

## Cosa viene eseguito

Il progetto compila per ARM parti di [nolfsrc](https://github.com/nolffan/nolfsrc/tree/f5bdcc130c4bbd71ef9f4ad184f5e697b41b14bb). Oltre al renderer moderno e a CBaseStream, usa il parser dei comandi, CCommandMgr, ObjectivesList, LTVector, il calcolo di CWeaponMgr per la traiettoria e l'aggiornamento dello stato CAIHumanStateAssassinate. Gli adattatori forniscono tempo, bersagli, percorsi e tiro. Il ciclo locale seleziona gli eventi da eseguire dai DAT e orchestra le fasi. Mancano ancora il server e il client completi di LithTech.

Per la prima missione il convertitore genera quattro file .lit con le superfici di PhysicsBSP, la prima immagine di LightAnim_BASE, una seconda coppia di coordinate UV, il cielo e gli oggetti statici risolvibili. I file .evt contengono comandi, punti della mappa e parametri da WEAPONS.TXT. Le pose vengono calcolate dai pesi dei modelli ABC e dalle gerarchie di ossa e interpolate tra fotogrammi su Vita. Le armi in mano agli avversari usano il punto RightHand. La variante del modello e l'arma dei singoli nemici possono differire dal PC.

| Scena | Lightmap | Oggetti statici aggiunti | Sequenza implementata |
|---|---:|---:|---|
| M01S01 | 5.012 | 47 | Difesa di Munroe, appartamento 12 e uscita |
| M01S02 | 13.163 | 195 | Hotel, cariche, guardie e ostaggi |
| M01S03 | 15.007 | 89 | Inseguimento e ritorno all'uscita |
| M01S04 | 12.282 | 33 | Rovine e costa |

Il cielo usa le cinque facce disponibili in M01S01 e M01S02. SNOW_DN.DTX manca nell'indice. In M01S02 quattro superfici usano uno sprite ancora escluso. Le ombre dinamiche, le luci animate, alcuni oggetti mobili e la simulazione dell'acqua restano incompleti.

## Compilazione e dati locali

Servono VitaSDK con vitaGL e vitashark, CMake, Ninja, un compilatore C++17 host, Python 3 con NumPy e Pillow e lo ZIP originale. Eseguire dalla radice della repo.

```sh
python3 port/import_source.py "/percorso/nolfsrc-f5bdcc130c4bbd71ef9f4ad184f5e697b41b14bb.zip"
./prepare-data.sh "/percorso/Games/NOLF"
./build.sh release
./test.sh
```

L'importatore verifica lo SHA-256 dello ZIP e preserva i sorgenti in upstream/nolf. La build genera i file adattati in build/generated. Le dipendenze esterne della build Windows non sono incluse nel download. Il convertitore verifica i sette REZ contro il manifest GOTY Europa e genera 61 coppie di file .bin e .col. Le texture sono lette direttamente dai due REZ principali tramite offset specifici di quella versione.

Installare localmente build/release/NOLF10001.vpk e copiare la cartella build/data/NOLF10001 in ux0:data/. Occorre libshacccg.suprx per la compilazione degli shader. Il VPK locale comprende una DTX e la geometria convertita di un modello dello ZIP. Senza i dati PC si vede solo il modello senza le texture originali e una texture del menu. Mantenere privati VPK, dati generati e archivi originali.

## Comandi

| Comando | Funzione |
|---|---|
| Stick sinistro e destro | Movimento e visuale |
| L / R | Mirare / sparare |
| Quadrato / triangolo | Ricaricare / alternare Dragunov e P38 |
| Croce | Interagire, riprovare o passare alla scena successiva |
| Cerchio | Spostamento assistito verso l'obiettivo corrente |
| Destra | Mostrare o nascondere obiettivo persistente e indicatori di aiuto |
| Su / giù | Selezionare direttamente una mappa, azzerando lo stato della scena |
| SELECT | Alternare missione ed esplorazione, ricaricando la scena |
| START | Uscire e salvare frames.csv |

Nell'esploratore, quadrato alterna mappa e modello, triangolo sospende la rotazione, sinistra e destra cambiano il dettaglio, croce mostra la texture del menu. L e R controllano la quota quando non è disponibile il pavimento.

## Limiti della missione

La prima scena inizia dopo l'introduzione. Le ondate sono ridotte, i tempi di attacco e le riserve di munizioni sono adattati e i nemici generici usano una logica di tiro semplificata. Il sistema riproduce i suoni di sparo delle due armi. Restano da integrare dialoghi, musica, filmati, salvataggi e continuità dell'inventario. I passaggi tra scene ripristinano vita e munizioni.

Alcune destinazioni restano irraggiungibili a piedi. Usare Cerchio quando appare Travel assist e Croce per interagire. Lo spostamento cerca un punto di appoggio con linea visiva libera. Alle rovine di M01S04 posiziona il giocatore sopra il fondale in attesa del nuoto. Questo percorso verifica solo una parte delle condizioni di missione. Il contatore di M01S02 si attiva dopo nove eventi tra disinneschi e salvataggi. Nel test si disinnescano otto cariche e si libera un ostaggio eliminando due guardie. L'uscita di M01S04 termina il prototipo.

## Verifiche

Il [replay assistito 00.02](docs/vita3k-mission-0002.txt) ha raggiunto quattro uscite in Vita3K, con nove eliminazioni nella prima scena e due nella seconda. La terza e la quarta verificano solo i passaggi tra obiettivi. Il VPK provato ha SHA-256 `7b6008f2e5f108f038e22c38309fd228ceaa05ebd392f4b4907d7223d2f4010d`. Il log dell'emulatore riporta 79 righe EXC_BAD_ACCESS, anche se il replay ha raggiunto la schermata finale. Non è stata verificata la stabilità su console. Il suggerimento X Continue può restare visibile anche alla fine del prototipo.

`./test.sh` verifica gli archivi convertiti e i percorsi logici con dati reali. I test C++ usano AddressSanitizer e UndefinedBehaviorSanitizer. Il controllo degli asset copre UV, indici, dimensioni, 10 mesh e 30 sequenze di animazione.

Il [registro della precedente build 00.01 su Vita3K](docs/vita3k-levels.txt) riporta i caricamenti e lo stato GL al termine dell'inizializzazione di ogni mappa. Il test ha caricato 61 geometrie. Il posizionamento a terra è riuscito su 56 mappe. M01S04, M06S03, M10S02, M12S04 e M13S03 usano la telecamera libera. Il percorso automatico in M01S01 ha verificato l'arresto presso la parete e il passaggio nel corridoio. Il log dell'emulatore contiene EXC_BAD_ACCESS durante il cambio delle texture e un errore di rilascio memoria in uscita. Verificare su hardware.

I file facoltativi nella directory dati attivano diagnostiche distinte. Usarne uno per volta, salvo bench.flag che può accompagnare gli altri.

- `mission.flag` attiva un replay assistito che mira e spara automaticamente, usa lo spostamento assistito e registra le transizioni in replay.log. Rimuoverlo per giocare manualmente.
- `walk.flag` riproduce gli input per 180 frame iniziali in M01S01. Le coordinate vengono registrate in walk.log.
- `tour.flag` passa alla mappa successiva ogni dieci frame. Il log levels.log si accumula tra avvii. Questo test interrompe il percorso di walk.flag.
- `bench.flag` termina dopo 180 frame iniziali e 3600 campioni. Senza flag si resta nella scena fino a START. Si conservano al massimo 3600 campioni. `python3 report.py frames.csv` misura ciclo CPU e intervalli di vblank. La frequenza non dimostra i frame nuovi presentati dalla GPU.

Per [psp2-tooling](https://github.com/Grarak/psp2-tooling) in futuro eseguire `./build.sh profile` e conservare build/profile con ELF, SELF, VPK e SHA256SUMS. Sul sistema Linux con DECI4P già attivo, installare quel VPK e durante l'esecuzione usare `./capture.sh /path/to/psp2-tooling /path/to/session build/run-001`. Il quarto core è solo sondato tramite affinità. Nessuna cattura CPU o Razor su console è disponibile.

## Lavoro residuo

1. Integrare client, server locale e classi di gioco del codice PC. Risolvere le dipendenze Win32, gli indirizzi x86 e le interfacce binarie dei moduli.
2. Completare il supporto per oggetti, script, porte, animazioni, IA, armi, obiettivi e salvataggi. Sostituire il movimento semplificato con la fisica originale.
3. Estendere le lightmap e il cielo alle altre mappe. Completare visibilità BSP, effetti e superfici animate.
4. Integrare interfaccia, audio, filmati e passaggio tra missioni. Verificare su PS Vita con e senza CapUnlocker. Misurare i colli di bottiglia con psp2-tooling prima di assegnare lavoro al quarto core.
5. Obiettivo di 60 FPS senza frameskip. Ripetere tre percorsi di 60 secondi in esplorazione, combattimento e scene con effetti, registrando clock, memoria di picco, tempi CPU/GPU e refresh persi separatamente dai caricamenti.
