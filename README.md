# Changhong TV remote controller

App Android che trasforma il telefono in un telecomando per le smart TV Changhong. Funziona sulla rete Wi-Fi di casa e non usa gli infrarossi.

Nasce per sostituire la funzione telecomando di **iSmartPhoneClient 3.0.012** (`com.changhong.emscreensynergy`), l'app ufficiale Changhong per queste TV. Quell'app è del 2016-2018 e sui telefoni recenti non si installa, per due motivi:

- dichiara `targetSdkVersion 18`, e da Android 14 il sistema rifiuta le app con target troppo vecchio;
- le sue librerie native esistono solo per ARM a 32 bit (`armeabi`), mentre telefoni come i Samsung dalla serie S24 in poi eseguono solo codice a 64 bit.

Non è l'app originale modificata. È un'app nuova, scritta in C. Dall'originale sono stati ricavati, analizzando il binario, solo il protocollo di rete e i codici dei tasti. Il dettaglio è in testa a `src/remote.c`.

## Cosa fa

- Trova la TV sulla rete locale da sola e si ricorda l'indirizzo per gli avvii successivi.
- Tasti disponibili: accensione, sorgente, muto, frecce e OK, menu, indietro, esci, volume, canali, tastierino 0-9 con cancella e OK, tasti colorati rosso, verde, giallo e blu.
- **SORGENTE** apre sulla TV la schermata di scelta dell'ingresso (TV, HDMI, AV...). Invia lo stesso codice del pulsante Home dell'app originale.
- Tenendo premuti volume, canali o frecce, il comando si ripete.
- I tasti volume del telefono regolano il volume della TV.
- Toccando la riga di stato in alto l'app ritenta la connessione.

Rispetto all'originale mancano il mirroring dello schermo, la ricerca vocale, la guida TV e la condivisione di file.

## Dove è stata provata

| | |
|---|---|
| TV | Changhong LED40UD3000ESIM(T), 40" UHD |
| Software TV | `CH_HLS51B-IM_DE_V24.0045`, piattaforma `C400F14-E7-C(G2)`, build del 6 aprile 2016 |
| Telefono | Samsung Galaxy S25 Ultra, Android 17 |

Con altri modelli Changhong della stessa generazione, che usavano iSmartPhoneClient, è probabile che funzioni, ma non è stato verificato. Le TV Changhong con Android TV usano un'altra app e un altro protocollo.

## Requisiti e installazione

- Android 7.0 o successivo, telefono a 64 bit (arm64-v8a).
- Telefono e TV sulla stessa rete. La TV deve essere accesa: da spenta non è raggiungibile in rete.

L'APK non viene da Google Play. Per installarlo bisogna permettere l'installazione da origini sconosciute. Play Protect può segnalare che l'app è sconosciuta o pensata per una versione precedente di Android.

## Come funziona il protocollo

Il protocollo si chiama IPP ed è stato ricostruito dalla libreria `libIppCore.so` dell'app originale.

1. **Ricerca.** Il telefono invia `A5 A5 08 00 "AIIP"` in UDP sulla porta 12426, sia in broadcast sia al gruppo multicast 239.200.201.202. La TV risponde sulla porta 9988 con `A5 A5`, lunghezza, il proprio IP, un id e il tipo di dispositivo (0x101 o 0x104).
2. **Connessione.** Il telefono apre una connessione TCP verso la TV sulla porta 8801.
3. **Comandi.** Ogni comando è un pacchetto lungo payload + 0x47 byte: `A5 A5 A5`, lunghezza a 32 bit, zeri, payload all'offset 0x32, un checksum finale che è la somma dei byte. Il payload di un tasto è `07 09 01 02 05 | codice (32 bit LE) | 05 | FF FF FF FF`.
4. **Heartbeat.** Ogni 5 secondi il telefono invia il payload `EE "HEART"`.

Se la TV non risponde alla ricerca UDP, per esempio perché il router filtra il multicast, l'app prova la porta TCP 8801 su tutti gli indirizzi della rete /24. Questa ricerca di riserva l'originale non la faceva.

L'elenco dei codici dei tasti è nei commenti di `src/remote.c`.

## Struttura del repository

```
src/
  remote.c      app completa: protocollo, rete, interfaccia, aggancio ad Android
  plat.h        dichiarazioni di libc, socket e API NDK (non serve l'NDK)
  font.h        font bitmap 5x7 usato per le scritte
  host.c        banco di prova su PC: disegna l'interfaccia in un'immagine e prova la rete
build/
  build.sh      compila e produce l'APK firmato
  stubs.py      crea libc.so, libandroid.so e liblog.so "vuote" usate solo per il link
  mkapk.py      manifest binario, resources.arsc, zip e firma v2, senza Android SDK
  icon.py       genera le immagini dell'icona
  res/          icona già generata
tools/
  reverse/      script usati per analizzare libIppCore.so e classes.dex dell'app originale
  test/         TV simulata e verifica della firma
```

## Compilazione

Non serve l'Android SDK. Servono:

- `clang` e `ld.lld` con supporto per il target `aarch64`, più `llvm-strip`;
- Python 3 con `cryptography` e `Pillow`.

```sh
sh build/build.sh
```

Lo script crea `dist/ChanghongTVRemote.apk` e ne verifica la firma.

La chiave di firma va in `signing/signkey.pem` ed è esclusa dal repository. Se manca, lo script ne crea una nuova. Un APK firmato con una chiave diversa però non si installa sopra l'app già presente: bisogna prima disinstallarla. Per pubblicare aggiornamenti installabili sopra la versione esistente va usata sempre la stessa chiave, conservata fuori dal repository.

Per provare la rete su PC senza la TV:

```sh
gcc -o host src/host.c -lpthread
python3 tools/test/faketv.py tv.log 15 & ./host n
cat tv.log
```

## Note

Progetto personale, non affiliato a Changhong né approvato da Changhong. "Changhong" e "iSmartPhoneClient" sono marchi dei rispettivi proprietari e qui servono solo a indicare con quali TV l'app è compatibile.

Il repository non contiene file, codice o librerie dell'app originale. Il protocollo è stato ricostruito solo per far funzionare il telefono con la TV.
