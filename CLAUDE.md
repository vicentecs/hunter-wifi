# hunter-wifi (fork marek-polak), adaptado para ESP-01

Firmware em `esp8266-hunter-sprinkler/` (PlatformIO). Controla um controlador Hunter pelo pino REM (protocolo SmartPort/Roam, lib `HunterRoam`).
O fork do marek-polak contém todos os commits do ecodina e mais 44; o clone do ecodina em `C:\Dev\ESP\hunter-wifi-ecodina` é só referência.

## Hardware

- Placa em uso: **ESP-01 preto (ESP8266EX, 1 MB)**, MAC `60:01:94:0b:2a:ab`, ambiente `esp01_1m`. Serial **`2AAB`**; na rede: `hunter-2aab.local` (ex.: `192.168.4.138`).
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
- O Wi-Fi fica na área de configuração do SDK e o MQTT e a senha da rede do ESP na EEPROM (seção abaixo): nenhum dos dois fica no LittleFS, então `uploadfs` e a atualização "Arquivos da página" não os apagam.

## Serial do ESP (`device.cpp`)

Não existe mais nome fixo (`X-CORE` saiu). Cada ESP se identifica pelo **serial**: os 4 últimos hex do chip id, que são o fim do MAC (`60:01:94:0b:2a:ab` → `2AAB`). Ele dá os tópicos MQTT (`hunter/2AAB/zone/N`, `/program/N`, `/result`, `/checkIn`), o ID de cliente MQTT e o endereço (`hunter-2aab`), o mDNS (`hunter-2aab.local`) e a rede própria (`Irrigacao-2AAB`). Assim vários Hunters dividem a mesma rede e o mesmo broker. 4 hex bastam para poucos controladores (escolha do usuário); trocar o ESP muda o serial e os tópicos. A página mostra o serial no topo e os tópicos reais em Ajustes → MQTT. Confirmado na placa: `/api/config` devolve `"serial":"2AAB"` e `hunter-2aab.local` responde; `X-CORE.local` não existe mais.

## Rede e configuração (`wifi.cpp`, `settings.cpp`, `web_server_config.cpp`)

- **Configuração na EEPROM** (`struct Settings` em `include/settings.h`): MQTT (liga, servidor, porta, usuário, senha), a senha da rede do ESP e o pedido de portal. O setor da EEPROM fica depois do LittleFS, fora dele. Mudou o layout da struct? Troque `SETTINGS_MAGIC`: dados antigos voltam ao padrão. Na primeira vez, um `/config.json` antigo (MQTT do firmware original) é migrado.
- **Boot:** conecta na rede salva por até 30 s. Sem rede salva, abre o portal. Sem conseguir conectar, abre a **rede própria** `Irrigacao-XXXX` (o serial; na placa atual `Irrigacao-2AAB`) com senha, servindo a página normal em **`10.10.10.1`**. O ESP fica em AP+STA e tenta a rede da casa a cada 2 min (tentar sem parar faz o rádio pular de canal e derruba quem está na rede do ESP). Com a rede da casa estável por 30 s, a rede própria fecha; perdida por 60 s, ela reabre.
- **Faixa `10.10.10.x` de propósito:** a rede da casa é `192.168.4.x`, a mesma faixa padrão do AP do ESP; com AP+STA as duas se confundiriam. O portal usa a mesma faixa.
- **Portal sob demanda:** `POST /api/config/portal` (botão "Reiniciar para configurar o Wi-Fi") grava `portalOnBoot`, reinicia e abre `WateringSystemAP` por 5 min, sem tentar a rede antiga no meio. A flag é apagada antes de abrir, para um travamento não prender o ESP no portal. Sem escolha, reinicia na rede de antes. O portal só configura o Wi-Fi; o MQTT saiu dele e fica na página.
- **Senha padrão** das duas redes: `irrigacao` (`PWD_AP` em `global_config.h`), trocável em Ajustes (8–63 caracteres). `setDebugOutput(false)` no WiFiManager: o debug dele imprimia a senha na serial.
- **API:** `GET /api/config` (estado do Wi-Fi, da rede própria e do MQTT; senhas nunca voltam, só `hasPassword`), `POST /api/config/mqtt` (`enable`, `server`, `port`, `user`, `pass` — vazio mantém —, `clear_pass=1`), `POST /api/config/ap` (`pass`). Todos os POST recusam pedido de outro site (403).
- **MQTT sem travar:** `mqttLoop()` só tenta com o Wi-Fi da casa conectado, a cada 10 s, com espera de conexão de 1 s (`espClient.setTimeout`). Prefira o servidor por IP: resolução de nome pode demorar mais. Testado na placa com o broker fora do ar: a página seguiu respondendo em ~0,1 s.
- Testado na placa: portal (abre com senha, fecha em 5 min, volta à AVNET) e configuração do MQTT. **Não testado:** a rede própria abrindo com a rede da casa fora do ar.

## Acessórios: relé de sensor e DHT11 (`relay.cpp`, `climate.cpp`)

- **Cada ESP pode ter nenhum, um ou os dois.** O build só diz em que pino cada um ficaria (`-DRELAY_PIN`, `-DDHT_PIN`); quem tem o quê é marcado em **Ajustes → Acessórios deste ESP** e fica na EEPROM (`relayEnable`, `dhtEnable`). Desmarcado, o pino fica como entrada e nada aparece na página. O ESP-01 não tem pinos livres: o cartão de acessórios nem aparece.
- **D1 mini (env `d1_mini`):** relé no **D1** (GPIO5, o Relay Shield), DHT11 no **D4** (GPIO2), REM do Hunter no D0 (GPIO16). Módulo de relé que liga em nível baixo: `-DRELAY_ACTIVE_LOW`.
- Campos novos da `Settings` foram acrescentados no fim, sem trocar `SETTINGS_MAGIC` (para não apagar o MQTT de quem atualiza): dados antigos têm lixo ali, então **só o valor `1` vale "sim"**. Siga a mesma regra em campos futuros, ou troque o magic.
- **Relé:** contatos **COM e NC** no laço dos bornes SEN do Hunter (no lugar do jumper ou em série com o sensor de chuva), chave do sensor do Hunter em **Ativo**. Relé desligado = rega normal; ligado = laço aberto = Hunter suspende tudo, inclusive os próprios programas. Sem energia ou reiniciando, o relé solta e o Hunter rega: um ESP morto nunca deixa o jardim sem água. O estado (`sensorSuspend`) volta no boot. Desmarcar o relé em Ajustes também libera.
  API `POST /api/sensor` (`suspend=1|0`); MQTT `{"action":"suspend"|"resume"}` em `hunter/<serial>/sensor` (sempre assinado; ignorado sem relé), estado retido em `hunter/<serial>/sensor/state` (`suspended`/`active`). Cartão "Irrigação do controlador" na aba Regar.
- **DHT11:** lido a cada 30 s no `loop()` (lib `adafruit/DHT sensor library`, só no d1_mini); a última leitura boa fica. `GET /api/climate` e `climate{}` em `/api/config`; MQTT retido em `hunter/<serial>/climate` (`{"temperature":24.0,"humidity":61}`). Cartão "Ambiente" na aba Regar, atualizado a cada 30 s.
- `POST /api/config/hw` (`relay=0|1`, `dht=0|1`); `hw{relayPin, dhtPin, relay, dht}` em `/api/config`.
- **Placas:** Wemos `1634` (MAC `5c:cf:7f:00:16:34`) e `17C5` (`5c:cf:7f:00:17:c5`), 4 MB; ESP-01 `B4EB` (`5c:cf:7f:06:b4:eb`, 1 MB, gravado do `master` sem acessórios). O `1634` tinha a rede `AVNET2G` salva de antes e, sem conseguir entrar, abriu a rede própria `Irrigacao-1634`: primeiro teste real da rede própria.
- Testado: build dos dois envs, página no servidor simulado, boot dos Wemos pela serial. **Falta:** relé e DHT11 nas placas (marcar em Ajustes e ver o relé estalar e a leitura chegar) e ver se o Hunter também bloqueia a rega manual pelo REM com o sensor aberto (varia por modelo).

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
  O nome com `littlefs` também vale como LittleFS (útil no formulário de reserva). Um LittleFS que comece com 0xE9 (é firmware) é recusado.
  No `esp01_1m`, `-DATOMIC_FS_UPDATE`: o LittleFS novo é gravado na área livre e copiado no boot, então envio interrompido não estraga a página. Nos envs d1_mini não cabe (FS de 1–2 MB) e a gravação é no lugar.
  Se `/index.html(.gz)` faltar, `/home` mostra um formulário mínimo de envio, gerado pelo firmware.
  Só um envio por vez: outro durante um envio recebe 409. Pedidos de outro site (CSRF: `Sec-Fetch-Site: cross-site` ou `Origin` diferente do Host) recebem 403 na API e na OTA; curl e Home Assistant não mandam esses cabeçalhos e passam.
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
- API valida zona 1–48, tempo 1–240 e programa 1–4 e responde 400 fora disso (antes aceitava e o `byte` dava a volta). MQTT `start` sem `time` válido é ignorado.
- O `loop()` não trava mais com o broker MQTT fora do ar (antes travava para sempre). Webhook (`result=`) só para `http://`, timeout de 2 s.
- "Parar tudo" na página envia uma parada por zona, em sequência; a API responde 503 quando a fila de 32 comandos do core enche, e a página espera e reenvia a mesma zona.

## Pendências (testar quando o Hunter estiver ligado ao ESP)

- **Parar e Parar tudo no controlador:** "parar" no protocolo do controle remoto é ligar a zona com 0 min (`stopZone` = `startZone(zone, 0)`). Ainda não se viu o Hunter obedecer, nem se "Parar tudo" durante um programa cancela o programa inteiro ou só pula para a próxima zona.
- **Ligar zona e programa** pelo ESP-01 no GPIO3: o protocolo só foi exercitado sem o Hunter na ponta.
- **Rede própria:** abrir com a rede da casa fora do ar (desligar o roteador ~2 min e procurar `Irrigacao-2AAB`, página em `10.10.10.1`).
- Ideias discutidas e não feitas: adiar ou pular agendamento (só pela entrada de sensor de chuva, com relé; o REM não tem atraso por chuva) e ler o estado do Hunter (o REM é de mão única; precisaria medir as saídas de 24 VAC, e o ESP-01 não tem pinos para isso).
