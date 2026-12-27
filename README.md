# ESP-DeskDeck v3

> **Compact, DIY macro-pad + weather display** — built around an ESP32-C3 Mini.

ESP-DeskDeck è un'alternativa fai-da-te ai macro-pad commerciali. Funge sia da **display informativo ambientale** (meteo in tempo reale su OLED) che da **macro-pad wireless a 4 tasti** configurabili via web.

## Star History

<a href="https://www.star-history.com/?repos=alessiosavi1%2Fesp-deskdeck&type=date&legend=top-left">
 <picture>
   <source media="(prefers-color-scheme: dark)" srcset="https://api.star-history.com/chart?repos=alessiosavi1/esp-deskdeck&type=date&theme=dark&legend=top-left" />
   <source media="(prefers-color-scheme: light)" srcset="https://api.star-history.com/chart?repos=alessiosavi1/esp-deskdeck&type=date&legend=top-left" />
   <img alt="Star History Chart" src="https://api.star-history.com/chart?repos=alessiosavi1/esp-deskdeck&type=date&legend=top-left" />
 </picture>
</a>

## Features


- ☁️ **Meteo real-time** via Open-Meteo API su OLED 128×32
- 🎮 **4 tasti macro wireless** configurabili (media, shortcut, URL)
- 🌐 **Web UI moderna** per configurazione e dashboard meteo
- 🧠 **mDNS** — trovato automaticamente come `esp-deskdeck.local`
- 📦 **OTA updates** — aggiorna il firmware via WiFi
- 📟 **Animazioni fullscreen** sul web (sole, nuvole, pioggia, neve, temporale, nebbia)

## Hardware

| Componente | Dettagli |
|-----------|---------|
| ESP32‑C3 Mini | Pin definiti nello sketch .ino |
| OLED 128×32 I2C | SSD1306, indirizzo 0x3C |
| 4x pulsanti | Collegati a GND, con pull-up interni |

### Collegamenti

| Componente | Pin ESP32 |
|-----------|-----------|
| OLED SDA | GPIO 8 |
| OLED SCL | GPIO 9 |
| Tasto 1 | GPIO 0 |
| Tasto 2 | GPIO 1 |
| Tasto 3 | GPIO 2 |
| Tasto 4 | GPIO 3 |

## Setup Rapido

### 1. Firmware (PlatformIO — raccomandato)

```bash
# Installa PlatformIO
pip install platformio

# Compila e carica
pio run -e esp32-c3-dev --target upload
```

Oppure con Arduino IDE: apri `ESP32_Meteo_C3_IP_Version9.ino`, modifica SSID/password, carica.

### 2. Script PC

```bash
pip install requests pyautogui keyboard
python pc_control.py
```

> `keyboard` potrebbe richiedere privilegi di amministratore su alcuni OS.

Lo script trova l'ESP **automaticamente** via mDNS — niente configurazione IP!

### 3. OTA Tool (Windows)

Scarica **`ESP-DeskDeck-OTA-Tool.exe`** dalla release o dalla cartella `ota-tool/` nel repo.

Basta doppio click — si apre una UI nel browser:

```bash
# O in alternativa dalla cartella del progetto:
ota-tool/ESP-DeskDeck-OTA-Tool.exe
```

1. Seleziona la board
2. Inserisci IP/hostname (default: `esp-deskdeck.local`)
3. Click su **Compila + Upload**

### 4. OTA Updates (via CLI)

Dopo il primo flashing via USB, puoi aggiornare via WiFi:

```bash
pio run -e esp32-c3-dev-ota --target upload
```

Oppure dall'Arduino IDE: seleziona "ESP32-C3 OTA" e inserisci `esp-deskdeck.local`.

## Azioni disponibili

| Azione | Descrizione |
|--------|-------------|
| `display_toggle` | Alterna OLED tra meteo e ora |
| `media_play` | Play/Pausa |
| `media_next` | Traccia successiva |
| `media_prev` | Traccia precedente |
| `media_vol_up` | Volume su |
| `media_vol_down` | Volume giù |
| `media_mute` | Muto |
| `ctrl_c` | Copia |
| `ctrl_v` | Incolla |
| `ctrl_z` | Annulla |
| `win_d` | Mostra desktop |
| `screenshot` | Screenshot |
| `open_site` | Apre un URL |

## Web UI · Minimal Premium

![Dashboard desktop con dati di esempio](docs/dashboard-1360.png)


Apri [la dashboard](http://esp-deskdeck.local/) sulla rete del dispositivo oppure usa il suo indirizzo IP. Tutti gli elementi grafici sono locali. La ricerca della città e le nuove rilevazioni richiedono Internet. In modalità access point usa `http://192.168.4.1/`.

- **Panoramica** mostra località, temperatura, vento, umidità, visibilità e data della rilevazione. Tocca la località per modificarla. Lo stato di connessione si riferisce all’ESP. Se l’orario della rilevazione resta invariato per 30 minuti nella sessione, la pagina segnala dati non aggiornati.
- **[Tasti](http://esp-deskdeck.local/tasti)** mostra i quattro GPIO in una griglia logica 2×2. Seleziona un tasto, scegli categoria e azione e premi **Salva tasto**. Per aprire siti inserisci un URL HTTP o HTTPS. Le bozze restano nella pagina durante una disconnessione. Le impostazioni del firmware restano in RAM fino al riavvio.
- **Display OLED** mostra un’anteprima. Per alternare meteo e ora premi il tasto fisico assegnato a **Cambia vista**. L’orologio web usa data e ora del browser. Le altre azioni richiedono `pc_control.py`.

[Dashboard mobile](docs/dashboard-390.png) · [Tasti desktop](docs/tasti-1360.png) · [Tasti mobile](docs/tasti-390.png)

### Sviluppo e verifica

Lo sketch nella radice contiene il firmware. `src/main.cpp` lo include per PlatformIO. I due profili usano la piattaforma Espressif32 6.12.0. La pagina HTML, CSS e JavaScript è in `web/index.html`. Dopo una modifica rigenera e includi anche `deskdeck_ui.h`, usato sia da PlatformIO sia da Arduino IDE.

```bash
python web/pack.py
pio run -e esp32-c3-dev -e esp32-c3-dev-ota
```

Per verificare le due viste in Chromium con risposte simulate, senza contattare la scheda, esegui dalla radice del progetto

```bash
python -m pip install playwright
python -m playwright install chromium
python tests/ui.py
```

Il test confronta anche la pagina compressa con il sorgente. La variabile facoltativa `CHROMIUM` indica un browser locale. Imposta `SCREENSHOTS=1` per rigenerare le immagini in `docs/`.

Le route `/` e `/tasti` servono la stessa pagina gzip dalla flash. La dashboard legge `/api/meteo`, `/api/view` e `/api/tasti`. Le letture periodiche si fermano quando la scheda del browser è nascosta. Le modifiche passano da `/set` e `/setbutton` con successiva rilettura. Il client PC continua a usare `/api/events`.

## Licenza

Copyright © 2026 Alessio Savinelli. Tutti i diritti riservati.
