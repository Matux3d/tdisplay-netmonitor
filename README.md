# NetMonitor T-Display S3

Monitor de qualidade de internet e sinal Wi-Fi em tempo real para a placa LilyGO T-Display-S3 (ESP32-S3), com histórico de 24 horas em CSV, painel web e instalador direto pelo navegador.

## Instalação via Navegador

1. Conecte a placa LilyGO T-Display-S3 ao computador via cabo USB-C.
2. Acesse o instalador pelo Google Chrome ou Microsoft Edge:
   https://matux3d.github.io/tdisplay-netmonitor/
3. Clique em Instalar e siga as instruções na tela.
4. Após reiniciar, conecte seu celular na rede Wi-Fi NetMonitor-Setup (senha: monitor123) para selecionar sua rede Wi-Fi doméstica (2.4 GHz).

## Funções dos Botões

- Botão Direito (GPIO 14) - Clique rápido: alterna entre a tela de Dashboard (números) e a tela de Gráfico histórico.
- Botão BOOT (GPIO 0) - Clique rápido: altera o brilho da tela (100%, 50%, 20% e 5%).
- Segurar por 3 segundos: apaga o Wi-Fi salvo e reabre a rede NetMonitor-Setup para reconfiguração.

## O que significa cada informação no display

### Tela 1 - Dashboard (Principal)
- IP (ex: XXX.XXX.XXX.XXX): endereço local do dispositivo na sua rede. Digite esse endereço no navegador do celular ou PC (no mesmo Wi-Fi) para abrir o painel web e baixar o histórico CSV.
- SAUDE (0 a 100%): nota geral da conexão combinando Ping, HTTP e sinal Wi-Fi.
  - Verde (80% a 100%): conexão ótima.
  - Amarelo (50% a 79%): conexão instável ou com lentidão.
  - Vermelho (abaixo de 50%): falhas graves ou queda de internet.
- PING (ms): latência (tempo de resposta) até o servidor DNS.
  - Abaixo de 50 ms: excelente.
  - Acima de 100 ms: lentidão na rede.
  - FALHA: sem resposta de ping (perda de pacotes ou queda).
- HTTP: código de resposta real da requisição ao servidor de teste (clients3.google.com/generate_204).
  - XXX (em verde): internet navegando normalmente, sem bloqueios ou erro de DNS.
  - 0, -1 ou >= 400 (em vermelho): falha ou bloqueio no acesso web.
- RSSI (dBm): força do sinal Wi-Fi recebido pela placa (quanto mais próximo de 0, melhor).
  - Até -65 dBm: sinal forte/excelente.
  - Entre -66 dBm e -75 dBm: sinal médio.
  - Abaixo de -75 dBm: sinal fraco (aproxime do roteador).

### Tela 2 - Gráfico Histórico
Exibe as últimas 120 amostras (1 amostra por minuto):
- Linha Verde: evolução da Saúde (%).
- Linha Azul (Ciano): evolução do Ping (escala de 0 a 300 ms).

## Painel Web (Acesso pelo IP)

Ao acessar http://<IP_DA_PLACA> no navegador, você pode:
- Visualizar os valores atuais da rede.
- Baixar Histórico CSV (últimas 24h / até 1440 amostras).
- Limpar Histórico salvo na memória interna.
- Reconfigurar Wi-Fi remotamente.
