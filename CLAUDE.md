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
  **Salvar no portal:** com `setTryConnectDuringConfigPortal(false)` (para não pular para a rede antiga), o `ESPAsyncWiFiManager` 0.31 **nunca** conecta na rede salva (`if (_tryConnect... and connectWifi(...))`): a tela dizia "salvo" e nada acontecia. Corrigido em 22/12/2026 com `setBreakAfterConfig(true)`: o portal fecha ao salvar e o `runSetupPortal()` conecta com `getConfiguredSTASSID()`/`getConfiguredSTAPassword()`, grava (persistent) e reinicia. Senha errada: fica gravada, o boot abre a rede própria e o botão do portal resolve.
- **Senha padrão** das duas redes: `irrigacao` (`PWD_AP` em `global_config.h`), trocável em Ajustes (8–63 caracteres). `setDebugOutput(false)` no WiFiManager: o debug dele imprimia a senha na serial.
- **API:** `GET /api/config` (estado do Wi-Fi, da rede própria e do MQTT; senhas nunca voltam, só `hasPassword`), `POST /api/config/mqtt` (`enable`, `server`, `port`, `user`, `pass` — vazio mantém —, `clear_pass=1`), `POST /api/config/ap` (`pass`). Todos os POST recusam pedido de outro site (403).
- **MQTT sem travar:** `mqttLoop()` só tenta com o Wi-Fi da casa conectado, a cada 10 s, com espera de conexão de 1 s (`espClient.setTimeout`). Prefira o servidor por IP: resolução de nome pode demorar mais. Testado na placa com o broker fora do ar: a página seguiu respondendo em ~0,1 s.
- **MQTT por WebSocket (`ws://`):** se o servidor salvo começa com `ws://host/caminho`, o `mqttApplySettings()` troca o cliente do PubSubClient pelo `WsClient` (`src/ws_client.cpp`): WebSocket mínimo feito aqui (RFC 6455, sem TLS, subprotocolo `mqtt`, frames binários mascarados, responde ping), ~3 KB de flash. Porta vem do campo Porta (80 pelo túnel). Sem mudança na EEPROM: é só o texto do servidor. O host do `ws://` passa por DNS (o túnel exige o nome no `Host`), então a primeira tentativa pode passar de 1 s; o handshake espera até 2 s.
  Gravado no 2AAB em 22/12/2026 e seguiu conectado pela 1883. **Ainda não testado por `ws://`**: depende da regra no Cloudflare que desliga o "Always Use HTTPS" em `ir-mqtt` (seção Broker).
- **`wss://` (TLS) no ESP-01, tentativa de 22/12/2026:** só com `-DMQTT_WSS` (padrão: desligado). BearSSL completo leva o firmware a ~532 KB: a OTA pela web cabia com ~500 bytes de folga (a partir de 428 KB rodando). `-DBEARSSL_SSL_BASIC` (511 KB) não serve: só tem cifras RSA estáticas e a Cloudflare recusa (testado com `openssl s_client`). O construtor do `WiFiClientSecure` já reserva a pilha do BearSSL (~6 KB) no boot.
  Resultado: a OTA de 532 KB não respondeu (HTTP 000), o ESP caiu do broker no meio do envio e **sumiu da rede** (nem ping). Recuperação: desligar e religar; se não voltar, gravar pelo cabo o firmware sem TLS (`pio run -e esp01_1m -t upload`). Conclusão provisória: TLS no ESP-01 não é viável junto com o servidor web e a OTA; usar `ws://` (porta 80) ou o Wemos.
- Testado na placa: portal (abre com senha, fecha em 5 min, volta à AVNET) e configuração do MQTT. Rede própria: o Wemos `1634`, com a rede antiga `AVNET2G` gravada, abriu `Irrigacao-1634` (log de 22/12/2026). **Não testado:** a rede própria abrindo com a rede da casa fora do ar.

## Broker MQTT (cloud-local)

- Mosquitto 2.1 (container `mosquitto`, app do CasaOS) no Raspberry Pi da casa: apelido SSH **`cloud-local`** (`pi@192.168.4.163`). O ESP usa **`192.168.4.163:1883`**, TCP sem TLS (o PubSubClient fala MQTT 3.1.1).
- Configuração no Pi em `/DATA/AppData/mosquitto/config/`: `mosquitto.conf` (`allow_anonymous false`, `password_file`, `acl_file`), `passwd` e `acl`. O original sem senha está em `mosquitto.conf.bak-20261222`. Mexeu? `docker restart mosquitto`.
- **Dois jeitos de cadastrar usuário (22/12/2026):** plugins em cadeia no `mosquitto.conf`, nesta ordem: **Dynamic Security** (`dynamic-security.json`, usuários que o painel cria pela API MQTT `$CONTROL/dynamic-security/v1`) e depois os arquivos `passwd` + `acl` (plugins `mosquitto_password_file` e `mosquitto_acl_file`, mesmo conteúdo de antes). A ordem importa: com os arquivos primeiro, o plugin de senha recusa quem não está no `passwd` e o admin da API não entra. Admin da API: `painel-admin` (senha no `~/mosquitto-credenciais.txt` e em `DYNSEC_*` no `.env` do painel). Padrão da API: `subscribe` e `publishClientReceive` em **deny** (sem isso um ESP novo lia tópicos alheios). Testado num broker de teste no Pi e depois no de verdade: usuários antigos reconectaram, ESP novo só usa `hunter/<SERIAL>/#`. Backup do antes em `config/backup-dynsec-20261222-2140/`.
- **Usuários dos arquivos:** `hunter-2aab` (o ESP, só `hunter/2AAB/#`) e `nodered` (todos os tópicos e `$SYS` para leitura; para Node-RED, Home Assistant e testes). As senhas ficam só no Pi, em `~/mosquitto-credenciais.txt` (modo 600). Não copie as senhas para o repositório.
- **Outro ESP:** cadastre no painel (`hunter-painel`): ele cria `hunter-xxxx` com senha aleatória, papel `esp-XXXX` só em `hunter/XXXX/#`, e mostra servidor, porta, usuário e senha uma vez para colar em Ajustes → MQTT do ESP. "Gerar nova senha do broker" na edição troca a senha; excluir o dispositivo apaga o usuário. Um usuário com o mesmo nome no `passwd` (`hunter-2aab`, `hunter-1634`) perde para o da API, que vem primeiro: ao gerar pelo painel, cole a senha nova no ESP. Jeito antigo, à mão: no `acl`, acrescente `user hunter-XXXX` + `topic readwrite hunter/XXXX/#`, depois `docker exec mosquitto mosquitto_passwd -b /mosquitto/config/passwd hunter-XXXX <senha>`, reinicie o container e grave usuário e senha no ESP (Ajustes → MQTT, ou `POST /api/config/mqtt`).
- Teste de ponta a ponta (dentro do container, com a senha do `nodered`): assine `hunter/2AAB/result` e publique `{"action":"stop"}` em `hunter/2AAB/zone/1`; o ESP responde `"Stop zone 1."`. Testado em 22/12/2026, também com acesso anônimo recusado e o `hunter-2aab` barrado fora do próprio tópico.
- **WebSocket (para ESPs remotos):** `listener 9001` + `protocol websockets` no `mosquitto.conf`, publicado só em `127.0.0.1:9001` no compose do CasaOS (`/var/lib/casaos/apps/mosquitto/docker-compose.yml`; backup `.bak-20261222`). Rota no Cloudflare Tunnel: `ir-mqtt.agitusdagalera.com.br` → `http://localhost:9001` (tem de ser `http://`: `tcp://` exige `cloudflared` no cliente). Mesmos usuários e ACL da 1883.
  Testado em 22/12/2026 com cliente Go (paho) no Pi: `ws://127.0.0.1:9001/` e **`wss://ir-mqtt.agitusdagalera.com.br:443/`** conectam com o usuário `painel`, "stop" na zona 1 volta "No error." do ESP; anônimo é recusado.
  **`ws://` na porta 80 não passa:** o "Always Use HTTPS" do domínio responde 301 para https e o handshake falha. Para um ESP sem TLS usar a 80, é preciso uma Configuration Rule no Cloudflare só para `ir-mqtt` desligando o "Always Use HTTPS" (e aí a senha do MQTT vai aberta até a Cloudflare).
- O Node-RED (`nodered-je05`) usava o broker sem senha e estava desligado quando a senha entrou: ao religá-lo, configure o usuário `nodered`.

## Acessórios: relé de sensor e sensor DHT (`relay.cpp`, `sensor.cpp`)

- **Cada ESP pode ter nenhum, um ou os dois.** O build só diz em que pino cada um ficaria (`-DRELAY_PIN`, `-DDHT_PIN`); quem tem o quê é marcado em **Ajustes → Acessórios deste ESP** e fica na EEPROM (`relayEnable`, `dhtEnable`). Desmarcado, o ESP não mexe no pino e nada aparece na página. O ESP-01 não tem pinos livres: o cartão de acessórios nem aparece.
- **D1 mini (env `d1_mini`):** relé no **D1** (GPIO5, o Relay Shield), DHT no **D4** (GPIO2, o shield DHT), REM do Hunter no D0 (GPIO16). Módulo de relé que liga em nível baixo: `-DRELAY_ACTIVE_LOW`.
- Campos novos da `Settings` foram acrescentados no fim, sem trocar `SETTINGS_MAGIC` (para não apagar o MQTT de quem atualiza): dados antigos têm lixo ali, então **só o valor `1` vale "sim"**. Siga a mesma regra em campos futuros, ou troque o magic.
- **Relé (sempre com o contato NC):** **COM e NC** no laço dos bornes SEN do Hunter (no lugar do jumper ou em série com o sensor de chuva), chave do sensor do Hunter em **Ativo**. Relé desligado = laço fechado = Hunter rega normal; ligado = laço aberto = Hunter suspende tudo, inclusive os próprios programas. Sem energia ou reiniciando, o relé solta e o Hunter rega: um ESP morto nunca deixa o jardim sem água. O estado (`sensorSuspend`) volta no boot. Desmarcar o relé em Ajustes também libera.
  API `POST /api/relay` (`suspend=1|0`); MQTT `{"action":"suspend"|"resume"}` em **`hunter/<serial>/relay`** (sempre assinado; ignorado sem relé), estado retido em `hunter/<serial>/relay/state` (`suspended`/`active`); `relay{available, suspended}` em `/api/config`. Cartão "Irrigação do controlador" na aba Regar. O tópico não é `/sensor`: esse é a leitura do DHT, que o painel assina.
- **DHT11 ou DHT22:** lib `beegee-tokyo/DHT sensor library for ESPx` com `AUTO_DETECT` (descobre sozinha se é DHT11, azul, ou DHT22, branco). Só inicia o pino depois de marcado em Ajustes. Lê a cada 60 s (a primeira 3 s depois de ligar) e publica **retido** em `hunter/<serial>/sensor`: `{"temp":24.5,"hum":61.2,"model":"DHT11"}` (formato que o painel lê). Leitura feita sem broker é enviada quando ele volta. Falhas não são publicadas; aparecem em `/api/config` → `sensor` (`available`, `pin`, `model`, `failures`, `temp`, `hum`, `age` em s) e em `GET /api/sensor`. Cartão "Ambiente" na aba Regar, atualizado a cada 30 s.
- `POST /api/config/hw` (`relay=0|1`, `dht=0|1`); `hw{relayPin, dhtPin, relay, dht}` em `/api/config`.
- **Placas:** Wemos `1634` (MAC `5c:cf:7f:00:16:34`) e `17C5` (`5c:cf:7f:00:17:c5`), 4 MB, gravar com `pio run -e d1_mini -t upload --upload-port COMx` (tem reset automático) e depois `-t uploadfs`; sem Wi-Fi salvo, abrem o portal `WateringSystemAP`. ESP-01 `B4EB` (`5c:cf:7f:06:b4:eb`, 1 MB, gravado do `master` sem acessórios). O `1634` tinha a rede `AVNET2G` salva de antes e, sem conseguir entrar, abriu a rede própria `Irrigacao-1634`: primeiro teste real da rede própria. Usuário MQTT `hunter-1634` criado em 22/12/2026 (senha em `~/mosquitto-credenciais.txt` no Pi); `17C5` e `B4EB` ainda não têm usuário no broker.
- O painel (`C:\Dev\ESP\hunter-painel`) guarda as leituras só de dispositivos cadastrados nele; ainda não mostra nem comanda o relé.
- Testado: build dos dois envs (d1_mini 431 KB, esp01_1m 428 KB: a OTA ainda cabe), página no servidor simulado, boot dos Wemos pela serial. **Falta:** relé e DHT nas placas (marcar em Ajustes e ver o relé estalar e a leitura chegar) e ver se o Hunter também bloqueia a rega manual pelo REM com o sensor aberto (varia por modelo).

## Divisão da flash: `eagle.flash.1m64.ld`

Escolhida para a atualização pela web (OTA) caber. O `Updater` do ESP8266 grava o firmware novo entre o atual e o início do LittleFS: precisa de firmware atual + novo, cada um arredondado para 4 KB (hoje 416 + 416 = 832 KB).
LittleFS começa em `0xEB000` (940 KB) no `1m64`, contra `0xBB000` (748 KB) no `1m256`, onde a OTA não cabe. Se o firmware passar de ~470 KB, a OTA volta a não caber: refaça a conta.

## Informações do ESP para o painel (`hunter/<serial>/info`)

- A cada conexão ao broker (e ao mudar os acessórios em Ajustes) o ESP publica **retido** em `hunter/<serial>/info`: `{"board":"Wemos D1 mini","flash":4096,"fw":"26.12.22.2130","mac":"…","ip":"…","rssi":-60,"relay":true,"dht":false}`. Menos de 200 bytes: cabe no pacote de 256 do PubSubClient.
- `board` vem da macro da placa no build (`ARDUINO_ESP8266_WEMOS_D1MINI`, `ARDUINO_ESP8266_ESP01`…, em `device.cpp`). `fw` é a hora do build: o `gzip_web.py` grava `include/fw_version.h` (fora do git) a cada build, e só o `device.cpp` o inclui, então só ele recompila.
- O `/info` traz também `ssid`, `reset` (`ESP.getResetReason()`: "Power On", "Software/System restart", "Exception", "Hardware Watchdog"…), `core` e `cpu` (MHz). Com isso passa de 256 bytes: `client.setBufferSize(384)` no `mqttApplySettings()` e `StaticJsonDocument<512>` (com 256 o JSON cortava os últimos campos sem erro).
- **Diagnóstico a cada minuto** (`mqttStatsLoop()`, não retido) em `hunter/<serial>/stats`: `{"up":374,"rssi":-52,"ch":8,"heap":34624,"blk":33288,"frag":3,"wdrop":0,"mconn":1,"mfail":0,"ap":false}` (tempo ligado em s, sinal, canal, memória livre, maior bloco, fragmentação %, quedas do Wi-Fi, conexões e falhas no broker desde o boot, rede própria aberta). Testado no `2AAB` em 22/12/2026: chega a cada minuto e o painel grava.
- Também em `/api/config` → `device.board`/`device.fw`, mostrados no cartão "Atualizar o ESP".
- O painel guarda o `/info` de qualquer serial e lista em Dispositivos os que falaram no broker e não estão cadastrados (botão "Cadastrar").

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

- **Placas em 22/12/2026:** ESP-01 `2AAB` de volta à rede (religado; `192.168.4.138`, MQTT conectado) e ESP-01 `B4EB` (sem Wi-Fi configurado, portal), os dois ainda no firmware antigo: atualizar pela web. Wemos `1634` e `17C5` gravados pela USB com o firmware do portal corrigido e o `/info`; o `1634` ainda tem `AVNET2G` gravada (abre `Irrigacao-1634`; usar "Reiniciar para configurar o Wi-Fi"). Depois: marcar acessórios em Ajustes, cadastrar no painel e colar o usuário do broker que ele gera.

- **Parar e Parar tudo no controlador:** "parar" no protocolo do controle remoto é ligar a zona com 0 min (`stopZone` = `startZone(zone, 0)`). Ainda não se viu o Hunter obedecer, nem se "Parar tudo" durante um programa cancela o programa inteiro ou só pula para a próxima zona.
- **Ligar zona e programa** pelo ESP-01 no GPIO3: o protocolo só foi exercitado sem o Hunter na ponta.
- **Rede própria:** abrir com a rede da casa fora do ar (desligar o roteador ~2 min e procurar `Irrigacao-2AAB`, página em `10.10.10.1`).
- **Acesso remoto ao broker** (o Hunter vai ficar em outro local): o lado do servidor está pronto (`wss://ir-mqtt.agitusdagalera.com.br`, seção Broker). Falta o firmware: cliente WebSocket com TLS no lugar do `WiFiClient`. No ESP-01 o TLS não cabe (firmware ~425 KB, teto ~470 KB para a OTA; a Cloudflare exige buffer de 16 KB), então o plano é um **Wemos D1 mini** (mesmo ESP8266, 4 MB, env `d1_mini`): testar se a RAM aguenta TLS + servidor web. Alternativas: ws:// na porta 80 (precisa da regra no Cloudflare, senha aberta) ou VPN entre as redes.
- Ideias discutidas e não feitas: adiar ou pular agendamento (só pela entrada de sensor de chuva, com relé; o REM não tem atraso por chuva) e ler o estado do Hunter (o REM é de mão única; precisaria medir as saídas de 24 VAC, e o ESP-01 não tem pinos para isso).
