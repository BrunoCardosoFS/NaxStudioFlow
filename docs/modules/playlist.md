# Módulo de Playlist e Automação de Blocos

O módulo de Playlist é o coração operacional do **NaxStudio Flow**. Ele exibe e gerencia a sequência contínua de blocos de programação (horários, blocos comerciais e blocos musicais) e controla o estado de cada áudio desde a fila até a finalização.

---

## 🧱 Anatomia de um Bloco na Playlist

Diferente de players convencionais onde a lista contém apenas arquivos de áudio, o `PlaylistListModel` modela toda a estrutura da programação como uma sequência linear de cinco tipos de itens (`ItemType`):

```text
┌──────────────────────────────────────────────────────────┐
│ [BlockMarker]  14:00   Nome do Programa                  │ ◄── Cabeçalho do Bloco (Horário + Nome)
│ ──┬── [StartMarker] BLOCO COMERCIAL                      │ ◄── Início da Subseção Comercial
│   │   [Media] Comercial 01.mp3                (Finished) │
│ ──┴── [EndMarker]   BLOCO COMERCIAL   1 item - 00:30:000 │ ◄── Fim Comercial (Resumo calculado)
│ ──────────────────────────────────────────────────────── │
│       [StartMarker] (Musical)                            │ ◄── Início da Subseção Musical
│       [Media] Artista - Música 01.mp3         (Finished) │
│       [Media] Artista - Música 02.mp3         (NO AR)    │ ◄── Item atual (m_playingRow)
│       [Media] Vinheta 01.mp3                  (PRÓXIMO)  │ ◄── Próximo item a entrar
│       [Media] Artista - Música 03.mp3         (Default)  │
│       [EndMarker]                    4 itens - 14:47:375 │ ◄── Fim Musical (Resumo calculado)
└──────────────────────────────────────────────────────────┘
```

1. **`ItemType::BlockMarker`**: Define o início visual de um bloco de horário (ex.: `"14:00"` - `"Nome do Programa"`). Reinicia o acumulador de horário estimado (`accumulatedTime`) para o horário do bloco.
2. **`ItemType::StartMarker`**: Abre uma seção interna dentro do bloco (`BlockType::Commercial` ou `BlockType::Music`).
3. **`ItemType::Media`**: Representa uma inserção de áudio real (`Music`, `Jingle`, `Commercial` ou `Other`). Herda automaticamente o `BlockType` do `StartMarker` ativo.
4. **`ItemType::EndMarker`**: Fecha a seção comercial ou musical, exibindo a quantidade total de itens (`itemsCount`) e a soma das durações (`totalDurationMs`) daquela subseção.
5. **`ItemType::Command` (Comandos)**: Inserções especiais arrastadas do Catálogo que não são arquivos de áudio comuns, mas executam ações automatizadas ao serem atingidas pela reprodução:
   - **Comando de Pausa (`CommandType::Pause`)**: Ao chegar nesta inserção, a faixa anterior reproduz até o seu `endPoint` completo (sem *crossfade* sobre a pausa), e o `PlaylistManager` interrompe a playlist (`Stopped` / `stop()`), marcando o comando de pausa imediatamente como `Finished` e promovendo o item seguinte a `PRÓXIMO` até que o operador pressione `Play` (ou `Next`).
   - **Comandos de Integração (ex.: OBS Studio)** *(planejado)*: Disparam ações externas quando a fila passa pelo comando, como enviar um sinal via WebSocket para o OBS Studio trocar de cena ou acionar uma fonte.
   - **Comando de Hora Certa** *(planejado)*: Dispara dinamicamente o anúncio do horário atual naquele ponto do bloco.

---

## ⏱️ Cálculo Automático de Metadados (`recalculateBlockMetadata`)

Sempre que um item é adicionado, inserido, removido ou movido na playlist, `PlaylistListModel::recalculateBlockMetadata()` percorre a lista atualizando todos os campos derivados:

1. **Horário Estimado de Execução (`estimatedTime`)**:
   - Parte do **horário real do relógio** (contínuo ao longo dos blocos, sem reiniciar nos `BlockMarker`) — enquanto a Playlist estiver parada ou pausada, é atualizado automaticamente a cada segundo pelo relógio principal.
   - Para a faixa `NO AR` (`Playing`), preserva o horário real de início da execução e projeta a entrada do próximo item somando apenas o tempo restante (`duração efetiva - posição atual`).
   - Para cada item futuro (`Next` / `Default`), atribui o horário acumulado (`"hh:mm:ss"`) e avança o acumulador somando a **duração efetiva** da faixa (descontando a sobreposição de mixagem `mixEnd`/`mixStart` quando configurada, inclusive entre blocos). Itens já finalizados (`Finished` / `Mixing`) mantêm seu horário anterior sem deslocar os próximos.
2. **Contadores e Somas de Subseções**:
   - Soma separadamente a quantidade de itens e a duração total do segmento comercial e do segmento musical, gravando os totais nos respectivos `EndMarker` e no `BlockMarker`.
3. **Derivação de Status (`PlaylistItemStatus`)**:
   - Itens acima de `m_playingRow` que ainda estão finalizando seu *fade-out* (cauda até `endPoint` em um slot `Tail`) permanecem no estado `PlaylistItemStatus::Mixing` (renderizados com 50px de altura, badge roxo `MIXANDO`, barra de progresso e contador de tempo continuando até `endPoint`), passando para `Finished` somente quando o áudio chega efetivamente ao `endPoint` (ou quando o player é encerrado/parado).
   - Caso uma faixa $M_3$ possua `mixStart` maior que a duração até `mixEnd` da faixa curta $M_2$ anterior, $M_3$ entra antecipadamente (`Playing` / `NO AR`) enquanto $M_2$ aguarda o instante exato de sincronismo (`PendingOverlay`) e, ao entrar em reprodução, assume diretamente `Mixing` (`MIXANDO`) junto com $M_1$.
   - Os demais itens já encerrados acima de `m_playingRow` recebem `PlaylistItemStatus::Finished` (renderizado de forma compacta com 32px de altura).
   - A linha `m_playingRow` permanece como `Playing` (renderizada com 50px de altura, badge vermelho `NO AR` e barra de progresso).
   - O primeiro item de mídia imediatamente após `m_playingRow` recebe `PlaylistItemStatus::Next` (badge amarelo `PRÓXIMO`).
   - Os demais itens futuros recebem `PlaylistItemStatus::Default`.
   - Em todos os cards não finalizados (`Default`, `Next`, `Playing`, `Mixing`), uma linha vertical amarela sutil nas posições proporcionais de `mixStart` e `mixEnd` — quando distintos de `startPoint`/`endPoint` — permite acompanhar em tempo real o cruzamento dos pontos de mixagem.
4. **Coalescência de `dataChanged`**:
   - Para evitar repintar a lista inteira desnecessariamente, o método tira um *snapshot* dos campos derivados antes do cálculo e emite `dataChanged` apenas para os intervalos contíguos de linhas que realmente sofreram alteração.

---

## 🔒 Regras de Segurança e Drag-and-Drop

Para impedir acidentes durante a transmissão ao vivo:

- **Trava de Linha em Reprodução (`row <= playingRow`)**:
  - Nenhum item que já foi tocado (`Finished`) ou que está atualmente `NO AR` (`Playing`) pode ser arrastado, removido ou receber outro item acima dele.
- **Restrição de Soltura entre Marcadores (`isDropRowBetweenMarkers`)**:
  - Um item de mídia só pode ser solto em uma posição `row` se o item imediatamente anterior (`row - 1`) for um `StartMarker` ou `Media` **e** o item na posição `row` for um `EndMarker` ou `Media`.
  - Isso garante que músicas ou comerciais nunca sejam soltos fora de um bloco ou entre um `EndMarker` e um `StartMarker`.
- **Recepção de Mídias do Catálogo**:
  - Além de reordenar itens internos (`Qt::MoveAction`), a playlist aceita o drop de arquivos vindos do `CatalogWidget` (`application/x-catalog-item`), inserindo-os na posição exata indicada pela linha amarela (`#eab308`) do `PlaylistView`.

---

## 🔄 Carregamento Dinâmico de Blocos, Persistência Local, "Abrir Programação" e Retenção de Histórico

Na inicialização do `Flow`, o controlador `PlaylistBlockSync` carrega sob demanda a janela inicial a partir do repositório SQLite anual (`data/blocks/<aaaa>.db`) — instanciando e persistindo no banco **apenas** os blocos que entrarão na janela exibida a partir de `data/blocks/templates/` (sem pré-criar o dia inteiro) — e posiciona a grade a partir do **bloco atual em andamento** (último bloco com horário menor ou igual ao horário atual; ex.: às `14:05` inicia em `14:00`). Todas as alterações feitas pelo operador (inserção de mídias/comandos, reordenação, movimentação entre seções/blocos, remoção e edição de mixagem no `MixEditor`) são sincronizadas automaticamente em tempo real com o banco local.

Para manter a visualização limpa e o consumo de memória enxuto durante transmissões 24/7, a Playlist opera como uma **janela deslizante dinâmica**:

1. **Botão "Abrir Programação" (`btnOpenSchedule`)**:
   - Localizado no `DockTop` ao lado do botão de Configurações (`btnSettings`).
   - Permite ao operador escolher **Data**, **Horário** e **Número de blocos** (pré-preenchido com o limite configurado nas Configurações e respeitando esse valor como mínimo).
   - O sistema localiza e carrega a programação de forma assíncrona a partir do **bloco matematicamente mais próximo** desse horário (ex.: `21:05` → `21:00`; `21:20` → `21:30`; `21:55` → `22:00`; em horários próximos da meia-noite como `23:50`, avança para `00:00` do dia seguinte), mantendo o áudio atual no ar até a leitura concluir e sem interromper a transmissão caso ocorra erro de I/O. Durante a reprodução subsequente, a janela deslizante segue o limite configurado em *Configurações → Playlist*.
2. **Janela Deslizante de Blocos (Padrão: 4 Blocos)**:
   - A Playlist mantém carregados simultaneamente **4 blocos** por padrão a partir do bloco atual (mínimo de `4` blocos, faixa `4..24` ajustável na Janela de Configurações).
   - Assim que a reprodução passa de um bloco para outro, o próximo bloco subsequente da programação é carregado (ou criado sob demanda) em background pelo `BlockStorageWorker` automaticamente no final da lista, inclusive atravessando a virada de dia e de ano (`2026.db` → `2027.db`), fechando automaticamente os bancos `.db` de anos que não possuem mais blocos abertos na Playlist.
3. **Retenção de Histórico de Inserções Finalizadas (Padrão: 10 Inserções)**:
   - No topo da lista, são mantidas as últimas **10 inserções já finalizadas (`Finished`)** por padrão (valor também configurável nas configurações).
   - Essa contagem de *"10 inserções"* **não contabiliza os marcadores** nem faixas ainda em `Mixing`. Quando todas as inserções de um bloco antigo deixam o histórico, seus respectivos marcadores também são removidos automaticamente da visualização (preservando os registros completos no SQLite).

