# Mad Max – Wasteland Storms (v0.9.3-beta1)

No Mad Max as tempestades só aparecem uma vez a cada 2 a 2,5 horas de jogo,
então a maioria das sessões não tem nenhuma. O **Wasteland Storms** deixa você
escolher a frequência e o tipo delas, ou desligá-las; pode manter uma
tempestade sem fim, e também põe sob o seu controle os redemoinhos (dust
devils) do deserto e o vento do jogo.

Ele usa os próprios comandos de tempestade do jogo, então toda tempestade é de
verdade: as mesmas tempestades de areia e de raios, os mesmos destroços, o
mesmo saque no olho da tempestade.

**Esta é uma versão beta.** Faça backup dos seus saves antes de testar.

## Novidades da 0.9.3-beta1

* **No storms**: desliga todas as tempestades, inclusive as do próprio jogo.
* **Permanent**: uma tempestade que não acaba.
* **Tipo de tempestade** (F6): qualquer, só de areia ou só de raios.
* **Dust devils** (F7 e Ctrl+Numpad): liga/desliga, e quantos, com que
  frequência, de que tamanho, quanto duram e a que distância aparecem.
* **O vento do jogo** (Ctrl+Numpad 8): de calmo a quatro vezes mais forte.
* O preset que se chamava **Off** agora é **Vanilla** (um `Preset=Off`
  existente continua funcionando).

## Teclas

| Tecla | O que faz |
|---|---|
| **F5** | Preset de tempestade (veja abaixo) |
| **F6** | Tipo: Any storm / Sandstorms / Thunderstorms |
| **F7** | Dust devils liga / desliga |
| **Ctrl+Numpad 1–7** | Ajuste dos dust devils (veja abaixo) |
| **Ctrl+Numpad 8** | O vento do jogo |
| **Ctrl+Numpad 0** | Dust devils e vento de volta ao do jogo |

Cada escolha aparece na tela e fica salva para a próxima vez. As teclas
Ctrl+Numpad precisam do NumLock ligado.

## Presets de tempestade (F5)

| Preset | Céu limpo entre tempestades |
|---|---|
| **Vanilla** | só as do jogo (a cada 2 a 2,5 horas) |
| **No storms** | nenhuma, nem as do jogo |
| **Frequent** | 4 a 9 minutos |
| **Uncommon** | 10 a 30 minutos |
| **Random** | 0 a 60 minutos, podem vir uma atrás da outra |
| **Permanent** | uma tempestade que não acaba |

O **No storms** usa o próprio interruptor de tempestades do jogo (o mesmo
que ele usa enquanto as tempestades estão bloqueadas), então o ciclo do jogo
também fica parado; uma tempestade em curso se dissipa em uns 30 segundos.
Trocar para outro preset religa as tempestades do jogo.

O **Permanent** cria uma tempestade e não deixa o timer dela acabar. Dentro
de uma fortaleza, acampamento ou outro abrigo a tempestade acaba para você,
como no jogo; quando você sai, outra se forma.

## Tipo de tempestade (F6)

**Any storm** deixa o jogo escolher, como antes. **Sandstorms** ou
**Thunderstorms** fazem toda tempestade criada pelo mod ser desse tipo. As
tempestades do próprio jogo continuam escolhendo o tipo sozinhas.

## Dust devils (F7, Ctrl+Numpad 1–7)

Os redemoinhos do deserto vêm de três geradores (pequeno, grande e enorme).
O jogo só os cria enquanto o vento está forte o bastante, então no jogo
original eles vêm e vão com o vento. Cada tecla Ctrl+Numpad sobe um nível e,
depois do máximo, volta ao mínimo; o nível 3 é o do jogo.

| Tecla | Fator | Níveis |
|---|---|---|
| Ctrl+Num1 | Vento necessário | muito forte / forte / **jogo** / leve / nenhum |
| Ctrl+Num2 | Ritmo | muito raro / raro / **jogo** / frequente / muito frequente |
| Ctrl+Num3 | Quantos ao mesmo tempo | ⅓ / ⅔ / **jogo** / ×2 / ×4 |
| Ctrl+Num4 | Quanto duram | ¼ / ½ / **jogo** / ×2 / ×4 |
| Ctrl+Num5 | A que distância | ×0,25 / ×0,5 / **jogo** / ×2 / ×4 |
| Ctrl+Num6 | Pausa depois de um | nenhuma / **jogo (0–1 s)** / 1–5 s / 5–15 s / 15–30 s |
| Ctrl+Num7 | Tamanho | só pequenos / **todos** / grandes e enormes / só enormes |

Às vezes o jogo mantém os geradores grandes desligados (por exemplo enquanto
as tempestades ainda estão bloqueadas no começo da história). Quando você
muda qualquer um desses fatores, o mod liga os geradores do tamanho escolhido.

## O vento do jogo (Ctrl+Numpad 8)

Calmo / metade / **o do jogo** / dobro / quatro vezes. É o vento que tudo no
jogo usa: vegetação, poeira e areia, chamas, efeitos e os dust devils. As
rajadas e mudanças continuam vindo, só mais fracas ou mais fortes.

## Como as tempestades funcionam

* **O intervalo começa quando a tempestade termina de verdade**, não quando
  foi disparada, então elas nunca se sobrepõem. O mod lê o estado do clima do
  jogo para saber quando a tempestade chegou e quando o céu limpou.
* **Só conta tempo de jogo.** Pausa, menus e alt-tab não adiantam a próxima.
* **Ele espera você estar ao ar livre.** Dentro de fortalezas, interiores,
  acampamentos e túneis o jogo nunca cria tempestade, e Gastown e os poços de
  enxofre têm clima próprio. Enquanto você estiver num desses lugares a
  contagem fica parada e continua quando você sai.
* **Dá para fugir de uma tempestade.** Ela é uma frente que se move: chega a
  quem espera parado uns 40 segundos depois de se formar e dura uns 5 minutos
  e meio. Quem dirige para longe rápido o bastante não é alcançado. Se ela não
  chegar em dois minutos, conta como perdida e a próxima é agendada
  normalmente — nunca uma em cima da outra.
* **Nenhum arquivo do jogo é alterado.** Tudo é feito na memória enquanto o
  jogo roda.

As mensagens na tela usam a fonte da interface do próprio jogo, lida dos
arquivos do seu jogo ao iniciar (o mod não distribui nenhum arquivo do jogo).
Elas só aparecem no mundo aberto, nunca dentro de uma fortaleza.

## Requisitos

* Mad Max (2015, PC).
* [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader/releases)
  do ThirteenAG — uma cópia (`dinput8.dll`) vem junto.

## Instalação

1. Copie o `dinput8.dll` para a pasta do jogo, ao lado do executável do jogo
   (`AVAMain.exe` na GOG, `MadMax.exe` na Steam; pule se já usa o ASI loader,
   por exemplo para o Enhanced Convoys).
2. Copie a pasta `scripts` para a pasta do jogo, ficando
   `<pasta do jogo>\scripts\WastelandStorms.asi` e `WastelandStorms.ini`.
   Atualizando de uma versão anterior, pode manter o seu
   `WastelandStorms.ini`: as opções novas começam com os valores do jogo.
3. Abra o jogo e carregue um save. Quando você estiver ao ar livre, uma
   mensagem mostra o preset e o tipo de tempestade.

Para desinstalar, primeiro troque o preset para algo diferente de **No
storms** (assim as tempestades do jogo voltam a ficar ligadas no seu save),
depois apague `scripts\WastelandStorms.asi` (e o `.ini` / `.log` ao lado).

## Configurações

`scripts\WastelandStorms.ini` (tudo também muda dentro do jogo):

```ini
[WastelandStorms]
Preset=Frequent        ; Vanilla, NoStorms, Frequent, Uncommon, Random ou Permanent
StormType=Any          ; Any, Sand ou Thunder
DustDevils=On          ; On ou Off
Hotkey=0x74            ; tecla que troca o preset (0x74 = F5, 0x75 = F6, ...)
StormTypeHotkey=0x75   ; tecla que troca o tipo de tempestade
DustDevilsHotkey=0x76  ; tecla que liga e desliga os dust devils
StartupNotice=1        ; 0 esconde a mensagem mostrada ao entrar no mundo
DustDevilWind=3        ; ajuste dos dust devils, níveis 1-5 (Cooldown 1-5, Size 1-4)
DustDevilRhythm=3
DustDevilCount=3
DustDevilLifetime=3
DustDevilDistance=3
DustDevilCooldown=2
DustDevilSize=2
Wind=3                 ; o vento do jogo: 1 calmo .. 3 o do jogo .. 5 quatro vezes
```

## Compatibilidade

* Funciona junto com o **Enhanced Convoys** (os dois podem ficar instalados).
* Mods de textura, modelo e dados: sem conflito, este mod não mexe em arquivo
  do jogo.
* **GOG** e **Steam**: os dois testados. O mod encontra cada função do jogo
  procurando no executável em execução. Numa versão que ele não conhece, se
  não achar algo, ele se desliga (ou desliga só aquele recurso) e avisa — o
  jogo continua seguro. Por favor avise o resultado, com o
  `scripts\WastelandStorms.log`.

## Limitações conhecidas

* O tipo de tempestade só vale para as tempestades criadas pelo mod.
* A tempestade permanente da borda do mundo (Big Nothing) é outra coisa e não
  é afetada.

## Problemas

Tudo o que o mod faz fica em `scripts\WastelandStorms.log` (a sessão anterior
fica em `WastelandStorms.previous.log`). As primeiras linhas dizem se cada
função do jogo foi encontrada.

## Créditos

* Reversr69, cuja tabela do Cheat Engine revelou o comando `storm.trigger` do
  jogo.
* ThirteenAG pelo Ultimate ASI Loader.
* MinHook (Tsuda Kageyu) e Dear ImGui (Omar Cornut) — veja
  `THIRD-PARTY-NOTICES.md`.
* **NordicTraveller**, que rodou as builds de teste da Steam e mandou os logs
  que tornaram o suporte à Steam possível.
* **liber88**, que deu de presente uma cópia do jogo na Steam, para a versão
  Steam poder ser testada diretamente.
* A comunidade de modding de Mad Max na Nexus Mods e o servidor do Discord
  **Mad Max Speedrunning & Modding**.
* Todo mundo que testou e deu retorno.
