# NOLF 1 per PS Vita

Prototipo nativo ARM per esplorare la geometria statica dei livelli GOTY a 960×544 con vitaGL. Il VPK usa il renderer moderno e CBaseStream di [nolfsrc](https://github.com/nolffan/nolfsrc/tree/f5bdcc130c4bbd71ef9f4ad184f5e697b41b14bb), una conversione offline dei BSP e un ciclo di esplorazione dedicato. Le missioni non sono ancora giocabili.

## Compilazione e dati locali

Servono VitaSDK con vitaGL e vitashark, CMake, Ninja, un compilatore C++17 host, Python 3 e lo ZIP originale. Eseguire dalla radice della repo.

```sh
python3 port/import_source.py "/percorso/nolfsrc-f5bdcc130c4bbd71ef9f4ad184f5e697b41b14bb.zip"
./prepare-data.sh "/percorso/Games/NOLF"
./build.sh release
./build.sh profile
./test.sh
```

L'importatore verifica lo SHA-256 dello ZIP e preserva i sorgenti in upstream/nolf. La build genera due file adattati in build/generated. Le dipendenze esterne della build Windows non sono incluse nel download. Il convertitore verifica i sette REZ contro il manifest GOTY Europa e genera 61 coppie di file .bin e .col. Le texture sono lette direttamente dai due REZ principali tramite offset specifici di quella versione.

Installare localmente build/release/NOLF10001.vpk e copiare la cartella build/data/NOLF10001 in ux0:data/. Occorre libshacccg.suprx per la compilazione degli shader. Il VPK locale comprende una DTX e la geometria convertita di un modello dello ZIP. Senza i dati PC si vede solo il modello senza le texture originali e una texture del menu. Mantenere privati VPK, dati generati e archivi originali.

## Comandi

| Comando | Funzione |
|---|---|
| Stick sinistro e destro | Movimento e visuale |
| Su e giù | Mappa successiva e precedente |
| L e R | Scendere o salire se manca il pavimento iniziale |
| Quadrato | Alternare scena e modello |
| Triangolo | Pausa della rotazione del modello |
| Sinistra e destra | Livello di dettaglio del modello |
| Croce | Mostrare o nascondere la texture di menu |
| START | Uscire e salvare frames.csv |

## Verifiche

Il [registro Vita3K](docs/vita3k-levels.txt) riporta i caricamenti e lo stato GL al termine dell'inizializzazione di ogni mappa. Il test ha caricato 61 geometrie. Il posizionamento a terra è riuscito su 56 mappe. M01S04, M06S03, M10S02, M12S04 e M13S03 usano la telecamera libera. Il percorso automatico in M01S01 ha verificato l'arresto presso la parete e il passaggio nel corridoio. Il log dell'emulatore contiene EXC_BAD_ACCESS durante il cambio delle texture e un errore di rilascio memoria in uscita. Verificare su hardware.

I file facoltativi nella directory dati attivano diagnostiche distinte. Usarne uno per volta, salvo bench.flag che può accompagnare gli altri.

- `walk.flag` riproduce gli input per 180 frame iniziali in M01S01. Le coordinate vengono registrate in walk.log.
- `tour.flag` passa alla mappa successiva ogni dieci frame. Il log levels.log si accumula tra avvii. Questo test interrompe il percorso di walk.flag.
- `bench.flag` termina dopo 180 frame iniziali e 3600 campioni. Senza flag si resta nella scena fino a START. Si conservano al massimo 3600 campioni. `python3 report.py frames.csv` misura ciclo CPU e intervalli di vblank. La frequenza non dimostra i frame nuovi presentati dalla GPU.

Per [psp2-tooling](https://github.com/Grarak/psp2-tooling) conservare build/profile con ELF, SELF, VPK e SHA256SUMS. Sul sistema Linux con DECI4P già attivo, installare quel VPK e durante l'esecuzione usare `./capture.sh /path/to/psp2-tooling /path/to/session build/run-001`. Il quarto core è solo sondato tramite affinità. Nessuna cattura CPU o Razor su console è disponibile.

## Lavoro residuo

1. Integrare client, server locale e classi di gioco del codice PC. Risolvere le dipendenze Win32, gli indirizzi x86 e le interfacce binarie dei moduli.
2. Integrare gestione degli oggetti, script, trigger, porte, modelli animati, IA, armi, obiettivi e salvataggi. Sostituire il movimento semplificato con la fisica originale.
3. Completare il rendering con visibilità BSP, lightmap, sky, effetti e superfici animate. Il convertitore salta 40 superfici prive di una risorsa risolvibile e 15 con sprite. I colori sui vertici approssimano l'illuminazione.
4. Integrare interfaccia, audio, filmati e passaggio tra missioni. Verificare su PS Vita con e senza CapUnlocker. Misurare i colli di bottiglia con psp2-tooling prima di assegnare lavoro al quarto core.
5. Obiettivo di 60 FPS senza frameskip. Ripetere tre percorsi di 60 secondi in esplorazione, combattimento e scene con effetti, registrando clock, memoria di picco, tempi CPU/GPU e refresh persi separatamente dai caricamenti.
