# ConnKeeper
Applicativo per la Systray di Windows che "tiene su" una connessione.

## Utilizzo
L'aplicativo, appena eseguito, finisce nella systray ed inizia a fare le sue chiamate.  
Con il click destro appare il menu contestuale che permette di modificare il file di configuraizone e monitorare lo stato delle chiamate fatte.  
Dallo stesso menu si esce dall'aplicativo.  

## Configurazione
Nel file __ConnKeeper.ini__ da mettere nella stessa directory dell'eseguibile si possono configurare:  
- `timeout`: l'intervallo in secondi tra le chiamate di keep-alive (minimo 5 secondi)  
- `address`: l'indirizzo URL utilizzato per _"tenere su"_ la connessione  
- `enableLog`: il flag che consente o meno la scrittura sul file di log __ConnKeeper.log__ (*1 - sì*, *0 - no*)  

Dal menu contestuale dell'applciativo si può creare/modificare il file di configurazione senza la necessità di crearlo a priori.  

Esempio di file ConnKeeper.ini:  
```
[Settings]
timeout=30
address=https://ifconfig.me
enableLog=1
```

## Compilazione
Per compilare il programma in Windows è stato utilizzato [w64devkit](https://github.com/skeeto/w64devkit).  

Si possono usare i segunti comandi:  

    windres -Isrc -O coff res/connkeeper.rc -o connkeeper_res.o
    g++ -std=c++17 -Wall -Wl,-subsystem,windows -s -fno-exceptions -fno-rtti src/connkeeper.cpp connkeeper_res.o -luser32 -lgdi32 -lkernel32 -lshell32 -lcomctl32 -lwininet -o ConnKeeper.exe

Oppure il classico makefile  

    make

## Rigraziamenti
Se ti è piaciuto questo repository: [offrimi un caffè virtuale](https://ko-fi.com/erebox_github).