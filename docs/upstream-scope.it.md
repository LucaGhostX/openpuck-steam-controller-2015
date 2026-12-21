# Ambito del port e componenti upstream esclusi

[English](upstream-scope.md) | Italiano · [README italiano](../README.it.md)

Questo fork è destinato allo Steam Controller originale del 2015 tramite il suo dongle USB su Raspberry Pi Pico (RP2040). OpenPuck originale è destinato a un hardware e a una generazione di controller differenti. Il port non mira a replicare tutte le funzionalità upstream.

| Componente originale | Stato nel fork RP2040 |
|---|---|
| Supporto scheda nRF52840, collegamento radio proprietario, associazione radio, diagnostica e strumenti RF | Non portati; la comunicazione con il controller avviene invece tramite il dongle USB originale. |
| Firmware e utility host ReversePuck, interfaccia terminale di pairing e sniffer RF | Non portati; strumenti separati destinati all'hardware radio originale. |
| Modalità Lizard indipendente e wake HID | Non portati. Le modalità configurabili dei trackpad di questo fork sono funzionalità distinte. |
| Autenticazione sperimentale per console PS5 (modalità 13 upstream) | Non portata né validata su RP2040. L'implementazione upstream usa un host USB esterno e un adattatore di autenticazione; il fork non supporta la console PS5. Il codice di emulazione DualSense conservato è una modalità separata, disabilitata. |
| Configuratore WebUSB originale, diagnostica specifica della scheda e utility di aggiornamento e gestione alimentazione | Non portati direttamente. Il fork usa una propria interfaccia WebHID, un proprio sistema di compilazione e una propria diagnostica. |
| Workflow originali, documentazione di sviluppo e test specifici della piattaforma | Non trasferiti integralmente; il fork dispone di istruzioni di compilazione e test propri. |

## Sorgenti originali e possibili sviluppi futuri

Il port è stato sviluppato a partire da [OpenPuck al commit `512a406e4749ee31b8887f57ad2f9160d89e9e80`](https://github.com/safijari/openpuck/tree/512a406e4749ee31b8887f57ad2f9160d89e9e80). Sorgenti, documentazione (compresa la [modalità console PS5](https://github.com/safijari/openpuck/blob/512a406e4749ee31b8887f57ad2f9160d89e9e80/docs/PS5_AUTH.md)) e strumenti originali rimangono disponibili nella cronologia upstream. La loro assenza dal fork non implica la loro rimozione dal progetto originale.

Un futuro branch sperimentale potrà adattare singoli componenti se saranno disponibili hardware e metodi di validazione adeguati. Prima dell'integrazione occorrerà verificarne la compatibilità con l'architettura RP2040 e il firmware corrente; ricopiare direttamente i file originali in questo branch non costituisce un aggiornamento supportato. Non è attualmente previsto né garantito un port PS5 o delle altre funzionalità.

Restano validi i crediti e le condizioni di licenza originali. Consulta [NOTICE](../NOTICE.md) e [LICENSE](../LICENSE).
