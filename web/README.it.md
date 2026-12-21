# Guida WebHID

[English](README.md) | Italiano | [Progetto](../README.it.md)

## Connessione e configurazione

Tieni premuti Start + Back + Left Grip per un secondo. Dopo il riavvio del Pico apri il [configuratore](index.html) in Chrome o Edge, premi Collega Pico e seleziona OpenPuck Configurator. Ricollega il dispositivo quando cambi pagina. Salva esplicitamente le impostazioni: si applicano al prossimo avvio normale. La lingua predefinita è l’inglese; puoi selezionare l’italiano senza riconnetterti. La preferenza non viene memorizzata.

Configura la modalità predefinita del trackpad destro, lo scambio indipendente dei pulsanti Nintendo e GameCube, l’intensità aptica e i contesti abilitati per ogni trackpad. I quattro layout touch DS4 sono originale (grip destro = pad sinistro, grip sinistro = click), condiviso (grip destro = entrambi, grip sinistro = click), incrociato (grip destro = pad sinistro, grip sinistro = pad destro) e separato (grip sinistro = pad sinistro, grip destro = pad destro). Nei layout incrociato e separato premi il pad attivo per il click touchpad.

## Acquisizioni Debug

Apri la [diagnostica](diagnostics.html) e riconnetti il Pico. Standard non supporta le acquisizioni. I log USB automatici sono disattivati di default: abilitali esplicitamente oppure arma una singola acquisizione USB o trackpad. Riavvia normalmente per iniziare. Salva tenendo premuti Start + Back + Left Grip per un secondo oppure con un pulsante normalmente aperto tra GP14 (pin 19) e GND (pin 18). I log USB possono essere salvati anche dopo la scadenza. Mantieni l’alimentazione fino al riavvio. Esporta ed elimina esplicitamente i log per liberare spazio; il controllo di capacità non cancella nulla automaticamente. Togliendo alimentazione perdi i dati non salvati. Se il salvataggio fallisce, riprova con GP14 mantenendo l’alimentazione. La traccia trackpad è circolare; una combo di salvataggio interrotta può congelarla.

## Credenziali PS4

Usa solo credenziali autorizzate: `key.pem` RSA-2048 non cifrato, `serial.txt` (16 o 32 cifre esadecimali) e `sig.bin` (256 byte). I file sono elaborati localmente e salvati sul Pico via USB. Lo stato di salvataggio non prova l’autenticazione della console. La flash non è cifrata; l’eliminazione non garantisce la cancellazione fisica. Non è previsto l’export delle credenziali.

## Aggiornamento firmware

Usa BOOTSEL dal configuratore o il pulsante fisico, poi copia l’UF2 su RPI-RP2. La pagina non carica automaticamente il firmware e non cancella la flash.

[Privacy](../docs/privacy.it.md) · [Crediti e licenze](../NOTICE.md)
