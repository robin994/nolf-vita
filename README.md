# NOLF 1 per PS Vita

La build 00.26 avvia T01S01 della campagna GOTY a 960×544 con vitaGL. La campagna completa resta in sviluppo. Il catalogo segue i 25 capitoli di MISSIONS.TXT e contiene 61 scene. SELECT apre il selettore anche durante la partita.

## Uscite dalle coperture nella 00.26

Le guardie si sporgono dagli angoli dal lato previsto dal livello, con le animazioni PC, e rientrano per ricaricare. Un colpo vicino le trattiene al riparo. Da alcune coperture possono sparare alla cieca. Aggiornare insieme il VPK e i dati EVTM e ABCC. [Prove e limiti](docs/mission-0026.txt)

## Coperture nella 00.25

Le guardie possono raggiungere e riservare le coperture e le postazioni di tiro dei livelli PC. Aggiornare insieme il VPK e i dati EVTL e ABCB. [Prove e limiti](docs/mission-0025.txt)

## Personaggi nella 00.24

Gli script possono riposizionare le guardie ai punti di ingresso del livello e orientarle verso un bersaglio. Aggiornare insieme il VPK e i dati EVTK. [Prove e limiti](docs/mission-0024.txt)

## Tempi degli script nella 00.23

I trigger di livello rispettano i ritardi di invio, gli intervalli fra contatti e le attivazioni periodiche. Aggiornare insieme il VPK e i dati EVTJ. [Prove e limiti](docs/mission-0023.txt)

## Combattimento subacqueo nella 00.22

Il fucile subacqueo spara con R e si ricarica con Quadrato. Senza SCUBA, dopo 15 secondi di immersione si inizia a perdere salute. M06S03 include i dieci sommozzatori richiamati da AllHell. Aggiornare insieme il VPK e i dati EVTI/ABCA. [Prove e limiti](docs/mission-0022.txt)

## Udito e gruppi nella 00.21

Le guardie possono sentire gli spari e avvisare i compagni. Il raggio dipende dall’arma e dalle capacità uditive della guardia. Lo stesso sistema inoltra gli avvistamenti dei corpi. Aggiornare insieme il VPK e i dati EVTH. [Prove e limiti](docs/mission-0021.txt)

## Corpi e allarmi nella 00.20

Le guardie e le telecamere possono individuare i corpi. Una guardia può avvicinarsi al corpo o raggiungere un pulsante di allarme secondo la reazione del livello. Con la polvere disponibile, Croce rimuove un corpo vicino. Aggiornare insieme il VPK e i dati EVTG/ABC9. [Prove e limiti](docs/mission-0020.txt)

## Zipcord nella 00.19

L + Su seleziona o ripone lo Zipcord. Mirare al gancio con lo stick destro e premere R per agganciare. Premere di nuovo R per sganciarsi prima dell’arrivo. Aggiornare insieme il VPK e i dati EVTF/ABC8. [Prove e limiti](docs/mission-0019.txt)

## Camera Disabler nella 00.18

Mirare alla telecamera a distanza ravvicinata e premere Croce per applicare il disattivatore. Sparare a una telecamera può far scattare l’allarme anche quando il colpo la distrugge. Installare insieme il VPK e i dati EVTE/ABC7. [Prove e limiti](docs/mission-0018.txt)

## Telecamere e allarmi nella 00.17

Le 120 telecamere di 22 scene ruotano secondo i parametri PC e possono avviare gli allarmi del livello. Le guardie ricevono i messaggi di gruppo e cercano il giocatore nella posizione segnalata. Aggiornare insieme il VPK e i dati .evt e .lit. [Prove e limiti](docs/mission-0017.txt)

## Strumenti nella 00.16

Croce usa l’accendino, il saldatore o la forcina vicino a un oggetto compatibile, se disponibili. Con il Code Breaker, Croce collega lo strumento al tastierino. Al termine della decodifica, Croce lo recupera. Per aggiornare occorre sostituire insieme VPK e dati EVTD/ABC6. [Prove e limiti](docs/mission-0016.txt)

## Porte e collisioni nella 00.15

Pattuglie e inseguimenti usano le decisioni di ObjectDLL per orientarsi davanti alle porte e attenderne l’apertura. Una pattuglia può ricalcolare il percorso dopo uno sblocco. Le travi inclinate bloccano il movimento soltanto dove intersecano il personaggio. [Verifiche e limiti](docs/mission-0015.txt)

## Ripresa della campagna nella 00.14

- Dopo il passaggio alla scena successiva, SELECT e poi Quadrato riprendono dall’ultimo ingresso salvato. Croce nel catalogo avvia la scena evidenziata da zero. In caso di sconfitta Croce ripristina lo stato di ingresso.
- EVTC legge le dotazioni supportate da MISSIONS.TXT. Con la moneta disponibile, L + Quadrato la lancia. Croce usa la forcina vicino a una serratura compatibile.
- La 00.14 richiede i nuovi file evento. [Verifiche e limiti](docs/mission-0014.txt)

## Oggetti mobili nella 00.13

Il server esegue 157 sequenze KeyFramer di modelli BSP oltre ai quattro bersagli del poligono. Il formato EVTB abbina i messaggi ai fotogrammi chiave. I modelli solidi con geometria interna usano una sezione BSP1 nei file di collisione. Per aggiornare occorre sostituire insieme eventi, geometria e collisioni.

[Verifiche e limiti della 00.13](docs/mission-0013.txt)

## Pattuglie nella 00.12

Il server usa la selezione delle tappe e le attese di CAIHumanStatePatrol. Il formato EVTB conserva gli ordini di pattuglia iniziali e distingue AITriggerable da ActivateTrigger. In assenza di un percorso valido gli attori possono restare fermi. La prova isolata delle pattuglie copre 150 percorsi con almeno due nodi in 34 scene. [Verifiche e limiti della 00.12](docs/mission-0012.txt)

## Documenti e fotocamera nella 00.11

- Croce raccoglie i documenti accessibili. Con gli occhiali disponibili, L + Triangolo attiva o disattiva la fotocamera, Su cambia ingrandimento e R scatta. Distanza, zoom e ostacoli condizionano lo scatto.
- Le 57 scene EVTB condividono il posizionamento dei modelli e dei punti di interazione. MoveToFloor usa le dimensioni ABC e le superfici di collisione iniziali del livello.
- [Verifiche e limiti della 00.11](docs/mission-0011.txt)

## Addestramento e dialoghi nella 00.10

- Il port compila le funzioni TriggerMsg, Increment e Decrement di EventCounter.cpp. Il convertitore conserva le soglie e i comandi di sette scene. EVTB include le risposte vocali e i comandi on e trigger dei 36 punti di scelta. I testi lunghi vanno a capo.
- In T01S03 le quattro cariche contano una volta ciascuna. Le armi del poligono e i gadget compaiono e spariscono secondo i messaggi del DAT. Il comando resetinventory rimuove l'equipaggiamento. La prova inizia senza fucile.
- Le prove automatiche e i loro limiti sono descritti in [mission-0010.txt](docs/mission-0010.txt).

Per provare direttamente T01S03 premere SELECT, scegliere The Assignment / T01S03 e premere Croce. Il selettore avvia una sessione nuova senza gli obiettivi ereditati dall’ascensore.

- EVTB include i tempi delle battute, i sottotitoli dal ClientRes PC e i comandi di inizio e fine. Il convertitore ha recuperato 2.824 campioni su 2.863 ID numerici delle sequenze delle 57 scene successive o esterne a M01. Per le battute senza campione usa la durata stimata dal testo. Il mixer legge un canale vocale alla volta da voice/ a 22.050 Hz. La regia delle cinematiche e la gestione dei dialoghi sovrapposti sono incomplete.
- La scelta dell’arma del poligono usa i quattro testi PC e i trigger del livello. Su e giù selezionano una risposta, Croce conferma. Sono disponibili modelli, animazioni, audio e parametri di tiro del revolver e del De Lisle. Il danno, la posizione delle mani e le munizioni restano approssimati. I quattro bersagli usano traslazioni lineari tra i punti originali.
- La raccolta degli oggetti è parziale. T01S03 usa i 14 modelli di intelligence indicati da INTELITEMS.TXT e il comando PickedUpCommand del DAT quando presente. Croce raccoglie un documento vicino. Il testo condivide lo spazio dei sottotitoli e può essere coperto dal parlato. Il comando destroy nasconde l’armatura della lezione senza modificare la protezione del giocatore. Croce usa la barretta sui lucchetti e sul manichino oppure la polvere sul corpo. I tre gadget hanno modelli e animazioni in prima persona. La moneta distrae la guardia, ma il proiettile in volo non viene disegnato. La polvere rimuove il corpo senza effetto particellare.
- Il port include la ricerca PC del nodo di fallimento della prova di furtività. La stima del rumore usa velocità e distanza. Non distingue ancora le superfici. L e destra cambiano lo stato della torcia per la prova di rilevamento, senza illuminazione dinamica. Posizioni e reazioni delle guardie derivano dal DAT, con modelli provvisori.

La verifica della 00.09 su Vita3K con i comandi manuali, partendo dal selettore, ha completato Basic Field Tactics dopo il dialogo con Loyd e raggiunto l’armatura di Advanced Field Tactics. I test isolati del poligono e degli eventi di furtività inviano messaggi agli oggetti reali del livello. Il percorso completo di T01S03 rimane da verificare.

## Campagna e sequenze nella 00.08

Il convertitore genera illuminazione, collisioni dinamiche ed eventi per tutte le scene e volumi di navigazione per le 52 mappe che li contengono. Le quattro scene di Misfortune in Morocco usano ancora la logica dedicata della 00.06. Le altre 57 ora usano EVTD e una parte delle classi del gioco. Le guardie impiegano modelli provvisori. L'avvio di una scena non garantisce di poterla terminare.

Le sequenze con comando di chiusura e CanSkip attendono Croce. Il port esegue i messaggi di chiusura e rispetta OneTimeOnly. Regia, dialoghi, audio delle sequenze e scelte interattive restano incompleti. L'atrio di T01S02 è separato dal set iniziale. Il comando originale del livello colloca Cate al punto ptp dopo il salto della sequenza. Il briefing la riconsegna al punto ptp2. In fondo al corridoio la chiusura della porta edoor1 avvia la discesa della cabina. Il piano della cabina è approssimato da una superficie rettangolare. Gli attacchi tra oggetti mobili restano incompleti.

Il test host in tests/mission.cpp usa input di movimento e interazione per raggiungere il briefing e l'uscita in ascensore. Il test di Berlino in tests/campaign.cpp controlla gli obiettivi 5030 e 5028 dopo la sequenza iniziale e invia direttamente il comando di uscita per verificarne la gestione. La prova su Vita3K con i tasti del controller emulato ha raggiunto l'atrio di T01S02 sulla revisione precedente alla correzione della cabina. Nel test rapido delle 61 mappe della 00.07 Vita3K ha registrato EXC_BAD_ACCESS durante i cambi di mappa. La causa resta aperta.

Nella 00.08 gli obiettivi attivi e completati passano alla scena successiva dello stesso capitolo durante la progressione normale. Riprovare ripristina gli obiettivi presenti all’ingresso. Scegliere una scena dal catalogo inizia una nuova sessione. Questi dati restano in memoria. Le prove di furtività di T01S03 dipendono anche dai comandi associati al dialogo, ancora incompleti.

Il [registro delle prove 00.08](docs/mission-0008.txt) riporta i due replay indipendenti su Vita3K. Il passaggio degli obiettivi tra scene è stato aggiunto dopo i replay e verificato sul computer.

## Novità della 00.06

Il client usa `CMoveMgr::UpdateControlFlags` e `UpdateNormalControlFlags` per i comandi normali del giocatore. La levetta conserva la sua intensità, con velocità diagonale limitata. A terra il salto avviene alla pressione, in acqua si può mantenere la risalita.

Le funzioni di `CLocalDriver` gestiscono la connessione locale e le code di messaggi. Il server pubblica posizione, orientamento, salute e stato visivo dei personaggi. Il client risolve gli identificativi con `CClientMsgObjectHelper` e `tbl_GetObject` e restituisce il bersaglio del colpo a `CMessageObjectHelper`. I pacchetti sono strutture locali dello stesso processo con un massimo di 128 attori. Questa implementazione usa solo ID validi nella scena corrente. Non supporta salvataggi o client PC in rete.

Le guardie usano le strategie di tiro e ricarica di `AIHumanStrategy.cpp`, con i parametri della P38 e del Dragunov ricavati da WEAPONS.TXT. Il port simula gli eventi di sparo con il ritardo dell’arma. L’assassinio di Munroe mantiene la sequenza dedicata. I trigger applicano la parte di `Trigger::Activate` che conta gli eventi e limita le attivazioni. Restano da integrare notifiche di contatto, audio, gestione completa delle classi e temporizzazione originale.

Il renderer legge il comando AlphaRef della texture DTX e applica la soglia anche ai materiali condivisi. In M01S01 la texture TROBJ0008.DTX con soglia 96 mostra i singoli cavi davanti ai tetti. Per i punti del percorso di Munroe il port cerca il pavimento e applica la distanza tra origine del modello e piedi nella posa di camminata.

## Cosa viene eseguito

Il progetto compila per ARM parti di [nolfsrc](https://github.com/nolffan/nolfsrc/tree/f5bdcc130c4bbd71ef9f4ad184f5e697b41b14bb). Oltre al renderer moderno e a CBaseStream, usa il parser dei comandi, CCommandMgr, ObjectivesList, LTVector, il calcolo di CWeaponMgr per la traiettoria, lo stato CAIHumanStateAssassinate, le routine di CAISense per la percezione e le funzioni di movimento di Door e RotatingDoor. Gli adattatori forniscono tempo, bersagli, percorsi e tiro. Il ciclo locale seleziona gli eventi da eseguire dai DAT e orchestra le fasi. Mancano ancora il server e il client completi di LithTech.

Dalla 00.04 il port usa anche `phys_ComputeFrameMove` di commonphysics.cpp durante il salto, la caduta e il nuoto, `CAIMovementHuman::Update` per gli spostamenti dei personaggi e `CAITarget::UpdateShootPosition` per l’errore di mira. Le guardie ricaricano l’arma e cercano l’ultima posizione vista per un tempo limitato. Le scelte casuali dei DAT e la dispersione delle armi hanno sequenze separate, riproducibili su ARM e host.

La 00.05 aggiunge i 916 volumi di navigazione della missione, estratti dai BSP locali. La ricerca usa `CAIPathMgr::FindPath`, `ReversePath`, `BuildPath`, `CAIVolume::Inside` e `CAIVolumeNeighbor::Init`. Gli adattatori gestiscono il grafo in memoria, la coda con priorità, i punti di passaggio e i riferimenti alle porte. Il codice generato evita divisioni per zero ai confini paralleli. La logica di ricerca si applica alle guardie che hanno perso di vista Cate. Per posizioni fuori dal grafo resta disponibile il tentativo diretto soggetto alle collisioni. I percorsi prescritti dalle sequenze di assassinio restano separati.

Per la prima missione il convertitore genera quattro file .lit con le superfici di PhysicsBSP, la prima immagine di LightAnim_BASE, una seconda coppia di coordinate UV, il cielo e gli oggetti statici risolvibili. I file .evt contengono comandi, punti della mappa e parametri da WEAPONS.TXT. Le pose vengono calcolate dai pesi dei modelli ABC e dalle gerarchie di ossa e interpolate tra fotogrammi su Vita. Le armi in mano agli avversari usano il punto RightHand. La variante del modello e l'arma dei singoli nemici possono differire dal PC.

| Scena | Lightmap | Oggetti statici aggiunti | Sequenza implementata |
|---|---:|---:|---|
| M01S01 | 5.012 | 47 | Difesa di Munroe, appartamento 12 e uscita |
| M01S02 | 13.163 | 195 | Hotel, cariche, guardie e ostaggi |
| M01S03 | 15.007 | 89 | Inseguimento e risposta di dialogo |
| M01S04 | 12.282 | 33 | Rovine, pozzo, grotta sommersa e costa |

Il cielo usa le cinque facce disponibili in M01S01 e M01S02. SNOW_DN.DTX manca nell'indice. In M01S02 quattro superfici usano uno sprite ancora escluso. Le ombre dinamiche, le luci animate, alcuni oggetti mobili e la simulazione dell'acqua restano incompleti.

## Compilazione e dati locali

Servono VitaSDK con vitaGL e vitashark, CMake, Ninja, un compilatore C++17 host, Python 3 con NumPy e Pillow, FFmpeg e lo ZIP originale. Eseguire dalla radice della repo.

```sh
python3 port/import_source.py "/percorso/nolfsrc-f5bdcc130c4bbd71ef9f4ad184f5e697b41b14bb.zip"
./prepare-data.sh "/percorso/Games/NOLF"
./build.sh release
./test.sh
```

L'importatore verifica lo SHA-256 dello ZIP e preserva i sorgenti in upstream/nolf. La build genera i file adattati in build/generated. Le dipendenze esterne della build Windows non sono incluse nel download. Il convertitore verifica i sette REZ contro il manifest GOTY Europa e genera 61 coppie di file .bin e .col. Le texture sono lette direttamente dai due REZ principali tramite offset specifici di quella versione.

Con i dati GOTY già convertiti e il VPK compilato, `python3 -B port/package_update.py` crea e verifica il pacchetto locale della 00.16.

Per aggiornare dalle versioni dalla 00.08 alla 00.25 installare il VPK della 00.26 e unire data/NOLF10001 dell’archivio di aggiornamento a ux0:data/NOLF10001, sostituendo i file omonimi. Sono necessari i nuovi file cast.bin e poses.bin insieme agli eventi, alla geometria, alle collisioni delle 57 scene EVTM e ai campioni PCM, incluso SPEARGUN. Da versioni precedenti o per una nuova installazione eseguire la conversione completa. Installare localmente build/release/NOLF10001.vpk e copiare la cartella build/data/NOLF10001 in ux0:data/. Occorre libshacccg.suprx per la compilazione degli shader. Il VPK locale comprende una DTX e la geometria convertita di un modello dello ZIP. Senza i dati PC si vede solo il modello senza le texture originali e una texture del menu. Mantenere privati VPK, dati generati e archivi originali.

## Comandi

| Comando | Funzione |
|---|---|
| Stick sinistro e destro | Movimento e visuale |
| L / R | Mirare / sparare |
| Quadrato / triangolo | Ricaricare / cambiare arma tra quelle disponibili |
| Croce | Interagire, riprovare o passare alla scena successiva |
| Cerchio | Saltare o risalire in acqua |
| Sinistra | Immergersi in acqua o camminare lentamente a terra in T01S03 |
| L + destra | Accendere o spegnere la torcia di addestramento |
| L + quadrato | Lanciare la moneta dopo la raccolta |
| Su / giù e Croce nei dialoghi | Scegliere una risposta e confermarla |
| Destra | Mostrare o nascondere obiettivo persistente e indicatori di aiuto |
| Su / giù in missione | Attivare o disattivare lo zoom fisso / mettere in pausa o riprendere |
| Su / giù in esplorazione | Cambiare mappa e azzerare lo stato della scena |
| SELECT | Aprire o chiudere il selettore della campagna |
| Nel selettore | Su e giù cambiano scena, sinistra e destra cambiano capitolo. Croce avvia, triangolo esplora, cerchio annulla |
| Durante una sequenza con indicazione Skip | Croce esegue la chiusura prevista dallo script |
| START | Uscire |

Nell'esploratore, quadrato alterna mappa e modello, triangolo sospende la rotazione, sinistra e destra cambiano il dettaglio, croce mostra la texture del menu. L e R controllano la quota quando non è disponibile il pavimento.

## Limiti della missione

La prima scena inizia dopo l'introduzione. Le ondate sono ridotte, i tempi di attacco e le riserve di munizioni sono adattati e i nemici generici usano una logica di tiro semplificata. Il sistema riproduce i suoni di sparo delle due armi. Restano da integrare dialoghi, musica, filmati, salvataggi e continuità dell'inventario. I passaggi tra scene ripristinano vita e munizioni.

## Percorso di Misfortune in Morocco

1. Proteggere Munroe alla prima finestra. Dopo le due ondate attraversare il corridoio e scendere le scale. Aprire le porte con Croce. Nell’appartamento 12 spostarsi lungo la finestra per avere una linea di tiro libera tra le imposte. Raggiungere l’uscita.
2. Sparare alla serratura del cancello. Il comando della cerniera apre entrambe le ante. Raggiungere la hall. Il contatore richiede nove eventi in totale tra disinneschi con Croce e salvataggi degli ostaggi.
3. Raggiungere il punto dell’inseguimento e scegliere con Croce di proseguire verso la costa. Il dialogo è ridotto a questa scelta.
4. Raggiungere le rovine, entrare nel pozzo, immergersi sotto il bordo di pietra, attraversare la grotta e risalire con Cerchio sulla sponda opposta. Proseguire fino alla costa.

La conversione conserva 72 oggetti mobili nei quattro DAT. La geometria visibile condivide la trasformazione con la collisione. Il riferimento fireFX è invisibile nel DAT. Le porte usano volumi rettangolari orientati. Il giocatore usa una colonna con gravità, gradini e galleggiamento. La percezione delle guardie usa i parametri SeeEnemy del gioco, con consapevolezza di base fissa. Mancano ancora navigazione tattica completa, interazioni generiche tra oggetti e tutte le varianti di script del PC.

## Memoria e rendering

La compilazione controlla il valore intero `ATTRIBUTE2=12` nel param.sfo contenuto nel VPK. Il collegamento allinea a 16 KiB le allocazioni GPU per cui vitaGL richiede pagine da 4 KiB. La funzione di rilascio resta quella di vitaGL. I materiali sono indicizzati per archivio, posizione e dimensione. Le copie condivise e gli atlanti delle quattro scene restano residenti fino al passaggio alle altre mappe o alla chiusura. Questo aumenta la memoria trattenuta durante la missione e riduce i ricaricamenti. Nei cambi scena il renderer termina il caricamento delle lightmap prima del primo disegno della geometria. Texture e lightmap mantengono la risoluzione precedente. L’uso effettivo della memoria su console rimane da verificare.

## Compilazione del client PC

`python3 -B port/client_units.py` genera `build/client-units/libltclient.a` con clientmgr2.cpp e clientmgr3.cpp per ARM. La prova adatta gli include e la sintassi degli header nella directory di build. Il VPK non collega ancora questa libreria. Restano da sostituire i servizi di Windows per thread, rete e caricamento del mondo e da verificare gli accessi a strutture con layout x86.

## Verifiche

Il [registro 00.06](docs/mission-0006.txt) distingue il replay di quattro scene dalla prova con i tasti del pad emulato, arrivata alla seconda difesa nell’appartamento 12. Il replay usa la revisione con la quota di Munroe corretta. La prova manuale usa la precedente revisione con la stessa correzione delle trasparenze.

La build `release` legge il controller. La build `verify` legge le azioni generate dai test e conserva lo stesso ciclo di simulazione. La verifica automatica copre il tratto giocabile dopo l’introduzione fino all’uscita della quarta scena. Il [protocollo di verifica](docs/verification.md) specifica cosa viene controllato e cosa rimane da provare manualmente.

Le [due prove 00.05](docs/mission-0005.txt) su Vita3K hanno completato 31.903 azioni ciascuna con registri di missione identici, a 4 e 16 aggiornamenti per immagine. La build manuale è stata verificata all’avvio. Il percorso automatico usa mira e movimento calcolati dal test host.

Il [test host 00.03](docs/mission-0003.txt) in tests/mission.cpp cerca percorsi su una copia delle collisioni. Esegue gli spostamenti sulla mappa effettiva con Collision::advance, mira e usa le interazioni tramite mission::frame. I percorsi automatici e la mira del test sono esclusi dal VPK. Ogni scena viene inizializzata separatamente. La verifica non copre il pad, il passaggio tra scene in vitaGL o una partita completa su console. Vita3K ha caricato la scena iniziale con due EXC_BAD_ACCESS nel log.

Il [replay assistito 00.02](docs/vita3k-mission-0002.txt) ha raggiunto quattro uscite in Vita3K, con nove eliminazioni nella prima scena e due nella seconda. La terza e la quarta verificano solo i passaggi tra obiettivi. Il VPK provato ha SHA-256 `7b6008f2e5f108f038e22c38309fd228ceaa05ebd392f4b4907d7223d2f4010d`. Il log dell'emulatore riporta 79 righe EXC_BAD_ACCESS, anche se il replay ha raggiunto la schermata finale. Non è stata verificata la stabilità su console. Il suggerimento X Continue può restare visibile anche alla fine del prototipo.

`./test.sh` verifica gli archivi convertiti e i percorsi logici con dati reali. I test C++ usano AddressSanitizer e UndefinedBehaviorSanitizer. Il controllo degli asset copre UV, indici, dimensioni, 20 mesh e 60 sequenze di animazione.

Il [registro della precedente build 00.01 su Vita3K](docs/vita3k-levels.txt) riporta i caricamenti e lo stato GL al termine dell'inizializzazione di ogni mappa. Il test ha caricato 61 geometrie. Il posizionamento a terra è riuscito su 56 mappe. M01S04, M06S03, M10S02, M12S04 e M13S03 usano la telecamera libera. Il percorso automatico in M01S01 ha verificato l'arresto presso la parete e il passaggio nel corridoio. Il log dell'emulatore contiene EXC_BAD_ACCESS durante il cambio delle texture e un errore di rilascio memoria in uscita. Verificare su hardware.

I file facoltativi nella directory dati attivano diagnostiche distinte. Usarne uno per volta, salvo bench.flag che può accompagnare gli altri.

- `walk.flag` riproduce gli input per 180 frame iniziali in M01S01. Le coordinate vengono registrate in walk.log.
- `tour.flag` passa alla mappa successiva ogni dieci frame. Il log levels.log si accumula tra avvii. Questo test interrompe il percorso di walk.flag.
- Solo nella build profile, `bench.flag` termina dopo 180 frame iniziali e 3600 campioni. Senza flag si resta nella scena fino a START. Si conservano al massimo 3600 campioni. `python3 report.py frames.csv` misura ciclo CPU e intervalli di vblank. La frequenza non dimostra i frame nuovi presentati dalla GPU.

Per [psp2-tooling](https://github.com/Grarak/psp2-tooling) in futuro eseguire `./build.sh profile` e conservare build/profile con ELF, SELF, VPK e SHA256SUMS. Sul sistema Linux con DECI4P già attivo, installare quel VPK e durante l'esecuzione usare `./capture.sh /path/to/psp2-tooling /path/to/session build/run-001`. Il quarto core è solo sondato tramite affinità. Nessuna cattura CPU o Razor su console è disponibile.

## Lavoro residuo

1. Integrare client, server locale e classi di gioco del codice PC. Risolvere le dipendenze Win32, gli indirizzi x86 e le interfacce binarie dei moduli.
2. Completare il supporto per oggetti, script, porte, animazioni, IA, armi, obiettivi e salvataggi. Sostituire il movimento semplificato con la fisica originale.
3. Estendere le lightmap e il cielo alle altre mappe. Completare visibilità BSP, effetti e superfici animate.
4. Integrare interfaccia, audio, filmati e passaggio tra missioni. Verificare su PS Vita con e senza CapUnlocker. Misurare i colli di bottiglia con psp2-tooling prima di assegnare lavoro al quarto core.
5. Obiettivo di 60 FPS senza frameskip. Ripetere tre percorsi di 60 secondi in esplorazione, combattimento e scene con effetti, registrando clock, memoria di picco, tempi CPU/GPU e refresh persi separatamente dai caricamenti.

## Licenza

Il codice scritto per questo port è distribuito con licenza [GPL-3.0](LICENSE). Il materiale di terzi mantiene i propri termini, elencati in [NOTICE.md](NOTICE.md). I file del gioco non sono inclusi.

This add-on is not made by or supported by Monolith Productions, or any of its affiliates and subsidiaries.
