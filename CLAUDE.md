# hunter-wifi (fork marek-polak), adaptado para ESP-01

Firmware em `esp8266-hunter-sprinkler/` (PlatformIO). Controla um controlador Hunter pelo pino REM (protocolo SmartPort/Roam, lib `HunterRoam`).
O fork do marek-polak contém todos os commits do ecodina e mais 44; o clone do ecodina em `C:\Dev\ESP\hunter-wifi-ecodina` é só referência.

## Hardware

- Placa em uso: **ESP-01 preto (ESP8266EX, 1 MB)**, MAC `60:01:94:0b:2a:ab`, ambiente `esp01_1m`. Na rede: `X-CORE.local` (ex.: `192.168.4.138`).
- O código é só ESP8266. A ESP32-C3 que fica na COM7 não roda este firmware sem portar (`ESP8266WiFi`, `ESPAsyncTCP`, `schedule_function` etc.); o usuário preferiu não portar.
- REM do Hunter no **GPIO3 (RX)** (`-DREM_PIN=3` no `platformio.ini`). GPIO0/GPIO2 precisam estar em nível alto no boot e o REM fica em nível baixo; TX solta lixo no boot. Com `REM_PIN == 3`, o `main.cpp` abre a serial em `SERIAL_TX_ONLY`: o ESP só transmite (9600 baud), nunca recebe.
- 3V3 do ESP → AC#2 (comum) do Hunter, como no README.

## Gravar

- Depois da primeira gravação pelo cabo, prefira a **atualização pela web** (seção abaixo): não precisa de gravador nem de reconexão.
- Gravador USB próprio para ESP-01 (CH340), **sem reset automático**: cada gravação exige tirar da USB e reconectar com a chave em programação. Firmware e arquivos são duas gravações, logo duas reconexões. Para rodar, chave em modo de uso.
- A porta COM muda conforme a porta USB (já foi COM6 e COM8). Confira com `Get-CimInstance Win32_PnPEntity | ? Name -match '\(COM\d+\)'` e confirme pelo MAC na saída da gravação.
- Use o PlatformIO em `~/.platformio/penv/Scripts/pio.exe` (não está no PATH):
  - firmware: `pio run -e esp01_1m -t upload --upload-port COMx`
  - arquivos da página: `pio run -e esp01_1m -t uploadfs --upload-port COMx`
- O `esptool.exe` do penv chamado direto falha com `'esptool' is not a package`; grave sempre via `pio`.
- `uploadfs` apaga o `config.json`, onde fica a configuração do MQTT (preenchida no portal do WiFiManager, rede `WateringSystemAP`). O Wi-Fi fica na área de configuração do SDK, fora do LittleFS, e sobrevive (confirmado na placa).

## Divisão da flash: `eagle.flash.1m64.ld`

Escolhida para a atualização pela web (OTA) caber. O `Updater` do ESP8266 grava o firmware novo entre o atual e o início do LittleFS: precisa de firmware atual + novo, cada um arredondado para 4 KB (hoje 416 + 416 = 832 KB).
LittleFS começa em `0xEB000` (940 KB) no `1m64`, contra `0xBB000` (748 KB) no `1m256`, onde a OTA não cabe. Se o firmware passar de ~470 KB, a OTA volta a não caber: refaça a conta.

## Interface web

- Fonte em **`web/index.html`** (página única, pt-BR, sem CDN, fontes do sistema). Edite ali, nunca em `data/`.
- `gzip_web.py` (pre-script em `[env]`) gera `data/index.html.gz` a cada build. O ESPAsyncWebServer serve o `.gz` com Content-Encoding gzip quando `/index.html` não existe. Não coloque `index.html` em `data/`.
- `data/runzone.html`, `runprogram.html` e `update.html` são só redirecionamentos para `/home#regar` e `/home#ajustes`, para as rotas antigas do firmware continuarem funcionando sem mexer em C++.
- Os antigos `css/` e `js/` estão em `unused-web-assets/`: nenhuma página os usava (carregavam do CDN), e não cabem nos 64 KB.
- API usada (GET): `/api/start/zone/N?time=M` (zona 1–48, 1–240 min), `/api/start/program/N` (1–4 = A–D), `/api/stop/zone/N`. A resposta só confirma o recebimento; o controlador **não informa o estado**. A tela "Regando…" é estimada no navegador a partir do último comando enviado daquele aparelho (localStorage `hunter-ui`), assim como nomes e quantidade de zonas.
- OTA pela página: `POST /doUpdate`, campo `update`. O firmware decide pelo nome do arquivo: se contém `spiffs`, grava o LittleFS. Por isso a página envia o LittleFS com o nome `spiffs.bin`.
  Testado na placa (firmware e LittleFS): o ESP responde 200 e reinicia sozinho em ~10 s.
  Pela linha de comando: `curl -H "Expect:" -F "update=@.pio/build/esp01_1m/firmware.bin;filename=firmware.bin" http://192.168.4.138/doUpdate` (para a página, `littlefs.bin` com `filename=spiffs.bin`). Rode `pio run` antes: mudar o `platformio.ini` faz o PlatformIO limpar `.pio/build` e o `firmware.bin` some.
  A OTA é recusada se o ESP iniciou em modo de programação (chave do gravador em GPIO0 = GND).
- Para testar sem placa: um servidor local que imite essas rotas e sirva `web/index.html` em `/home`.
- No iPhone, o Safari dá zoom em campos com fonte menor que 16 px; os campos usam 16 px.

## OTA no firmware (`src/ota.cpp`)

Corrigido em relação ao original, que respondia no primeiro pedaço do envio: o cliente parava de mandar e a gravação travava em ~30%.
- A resposta sai só em `handleUpdateDone`, depois do arquivo inteiro: 200 se gravou, 500 com o erro do `Updater` se não. O reinício acontece em `otaLoop()` (chamado no `loop()`), 1 s depois, para a resposta chegar ao cliente.
- Um envio anterior interrompido deixa o `Updater` "rodando" e o `begin()` recusaria o próximo; ele é descartado no início.
- Para o LittleFS, o `begin()` pede o tamanho da partição (`FS_end - FS_start`), porque o tamanho da requisição inclui o envelope multipart e passaria de 64 KB.

## Outras mudanças feitas no fork

- Removida do `platformio.ini` a dependência `me-no-dev/ESP Async WebServer@^1.2.3`: não existe mais no registro e quebrava o build. A que vale é `ottowinter/ESPAsyncWebServer-esphome`.
- `REM_PIN` em `global_config.h` agora aceita definição pelo build (`#ifndef`); o padrão continua 16 para o D1 mini.
