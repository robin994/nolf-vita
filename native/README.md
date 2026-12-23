# NOLF Vita, motore originale

Il motore LithTech, `ObjectDLL` e `ClientShell` di *No One Lives Forever* compilati per ARM.
Il prototipo in `../port` resta come riferimento.

| Cartella | Contenuto |
| --- | --- |
| `src` | sorgenti importati e modificati (git locale, ignorato dal repository) |
| `patches/port.patch` | tutte le modifiche a `src` rispetto all'importazione |
| `platform` | Win32, audio (`miles`), musica (`music`), avvio |
| `render` | renderer su vitaGL |
| `tools` | compilazione e prove |

## Comandi

- `tools/go.sh SECONDI [argomenti]`: compila, collega, crea il VPK ed esegue in Vita3K.
- `tools/levels.py [-j N] [-t SEC] [LIVELLO...]`: prova i livelli in parallelo (`M01S01#2` ripete).
- `tools/campaign.py [-t SEC] [-e SEC] [-x ARGOMENTI] [-o USCITA] [-b CARTELLA della build] TRATTO...`: percorre le missioni in sequenza con le uscite vere
  (`0-25` = tutta la campagna). `-e 0.3` attiva uno a uno gli eventi di ogni livello, `-x "+AutoSave 1"` salva e ricarica in ognuno.
- `-x "+AutoFight 0.4 +AutoDeath 1"` affronta i nemici con tutte le armi, poi fa morire il giocatore e riprende il livello.
- `tools/giro.sh MINUTI [argomenti]`: compila, aggiorna l'eboot sulla console, avvia, sorveglia e stampa i fotogrammi per livello.
- `tools/vita.py`: `vpk`, `dati`, `eboot`, `log`, `avvia`, `segui MINUTI`, `chiudi`, `stato` (FTP 1337, comandi 1338). Con lo schermo spento l'app resta sospesa: `avvia` lo accende.
- `tools/tempi.py [REGISTRO]`: tempi del momento più lento di ogni livello, da un registro della console. Le prestazioni si misurano solo lì.
- `render/jobs.cpp`: più core. Principale sul core 0; due aiutanti riempiono i vertici di personaggi e mondo (`src/modern/render/mrjobs.h`); il server (`CServerMgr::Update`) gira sul core 1 mentre il principale disegna la scena, da `nolf_server_kick` a `nolf_server_join`. Il codice del client non gira mai insieme al server; una texture da caricare lo attende. Lo stato della visita di visibilità è doppio (`fntdraw.cpp`).
- `render/rdqueue.*`: code di pacchetti immutabili fra i thread del renderer. `calls` porta le chiamate del motore al thread della scena
  (`nolf_scene`, core 2), `gl` quelle a vitaGL. Il principale può stare avanti di un fotogramma.
- `src/modern/render/mrcollect.h` e la fine di `mr_scene.cpp`: il principale cerca ciò che è visibile, anche negli specchi, e lo copia (oggetti, particelle, griglie, tempi delle
  animazioni, risultati delle funzioni del gioco); foglie, poligoni, luci, pelle e disegno stanno sul thread della scena, mentre il server è sul core 1
  e il principale, aspettandolo, aiuta coi vertici. Se la scena non si può copiare (menu, primi fotogrammi di un livello) il principale aspetta.
- Modelli: `mr_models.cpp` prepara una volta per pezzo e livello di dettaglio vertici, pesi e coordinate in fila (`MRSkin`, al massimo 5 MB, liberati da `Model::~Model`); le matrici dei nodi si calcolano negli aiutanti all'inizio della scena.
- Visibilità: `fntdraw.cpp` ricorda la discesa nell'albero del mondo (`VisPlanQ488`), il server la rifà un aggiornamento su quattro o quando un oggetto sta per spegnersi. Righe `visita client/server`, `lavori` e `modelli pronti` nelle statistiche.
- `+RenderThread N`: 0 tutto sul principale, 1 vitaGL a parte, 2 scena e vitaGL a parte (predefinito), 3 scena e vitaGL ognuna sul suo thread.
- `NOLF_CORSE=1 NOLF_CORSE_SCENA=1 zsh tools/profilo.sh`: build che elenca (`tools/corse.py`) le funzioni eseguite dal principale mentre la scena si disegna.
- `tools/pila.py REGISTRO ELF`: traduce le righe `THREAD`/`PILA` di un blocco sulla console, dove l'indirizzo di caricamento cambia.
- `tools/align.py` e `align.dat`: `nolfcc` tratta i float come non allineati, tranne gli accessi in `align.dat`, visti sempre allineati nei 65 livelli. Per rifarlo: `touch tools/nolfcc`, compilare con `NOLF_ALIGN=profile`, `campaign.py -o campagna-align 0-3 4-8 9-14 15-19 20-25`, `align.py -m align.dat ../build/campagna-align/emu*/ux0/data/nolf/align.bin`, poi `touch tools/nolfcc` e compilare. Un accesso nuovo o cambiato torna da solo al modo sicuro.
- `tools/misura.sh MISSIONE [SEC per livello] [SEC in tutto]`: installa l'ultima build sulla console e mostra i tempi. `NOLF_VPK=CARTELLA` ne sceglie un'altra.
- `tools/livello.sh NOME MISSIONE LIVELLO [SEC] [RIGHE]`: misura un solo livello sulla console e chiude; registro in `../build/vita/NOME.log`. `NOINST=1` usa la build installata, `PASSO` i secondi sui livelli prima (22 per il 18.1).
- `tools/profilo.sh`: build di profilo per funzione in `../build/prof` (`platform/sprof.c`). Si installa con `NOLF_VPK=$PWD/../build/prof/build/native/vpk tools/misura.sh 8 60 90`; poi `vita.py prendi prof.bin FILE` e `profilo.py FILE ELF -3 0`. Le funzioni piccole pesano più del vero.
- `NOLF_CORSE=1 FORCE=1 tools/profilo.sh`: build che registra le funzioni eseguite dal principale e dal server in parallelo (`corse.bin`); `tools/corse.py ELF corse.bin...` le elenca. In comune devono restare solo calcoli e letture: l'albero del mondo è condiviso, quindi il disegno non deve interrogarlo dopo `nolf_server_kick`.
- `NOLF_PROF_TLS=nolf_server_tls tools/profilo.sh`: come sopra, ma per il thread del server.
- `tools/scatti.sh`: scarica le immagini della console in `../build/vita/scatti.png`.
- `tools/report.py`: aggiorna `../docs/stato-port.html` dai registri; i testi sono in `../docs/stato-port.json`.
- `tools/hang.sh REGISTRO`: traduce le righe `PILA` di un blocco.

La LiveArea è in `assets/sce_sys` (da LiveAreaDesigner, PNG a 256 colori) e la impacchetta `tools/vpk.sh`.

Il VPK è `../build/native/vpk/nolf.vpk`; i dati originali vanno in `ux0:data/nolf`.

File facoltativi in `ux0:data/nolf`: `args.txt` (argomenti), `shots.txt` (statistiche ogni N secondi; `5 2` salva anche le immagini, ma la rilettura dello schermo può bloccare Vita3K),
`hang.txt` (dopo N secondi senza fotogrammi scrive la pila nel registro), `pad.txt` (copione del pad).

Menu Options > Display: `Frame rate limit` (`VSync`, 60 fps, attivo se non cambiato, subito effettivo) e `Antialiasing` (`Off`, 2x, 4x MSAA). vitaGL sceglie i campioni solo all'avvio: `vita_main.cpp` legge `Antialiasing` da `autoexec.cfg` e `args.txt`, quindi vale dal riavvio del gioco.
Gli strumenti di misura passano `+VSync 0`; con `vita.py avvia` va aggiunto a mano. `EXTRA="+Antialiasing 4" tools/misura.sh ...` misura l'antialiasing.

I testi dei menu moderni (`src/modern/cres/*.rc`) mancano nei dati originali: `tools/cres.py` li mette nel programma (`platform/win32/cres.inc`).

I vertici stanno in 10 buffer riusati a rotazione: `glFinish` solo tra due fotogrammi, perché a metà scena cancella la profondità. L'anello dei comandi GXM è di 1 MB (`vglSetVDMBufferSize`): con quello predefinito Vita3K cade ai cambi di livello.

Diagnosi: `WRAPDEF=-DVGL_GUARD tools/go.sh ...` controlla i bordi dei blocchi della memoria grafica.

## Pulsanti predefiniti

| Pulsante | Azione | Pulsante | Azione |
| --- | --- | --- | --- |
| R | sparo | L | tipo di munizioni |
| Croce | salto | Cerchio | abbassarsi |
| Quadrato | azione | Triangolo | ricarica |
| Destra / Sinistra | arma successiva / precedente | Su / Giù | zoom |
| Select | obiettivi | Start | menu |
| Touch posteriore sinistro | torcia | Levette | movimento, visuale |
