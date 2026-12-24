# Sincronização com NaxServer e Armazenamento Local

O **NaxStudio Flow** opera sob uma filosofia **Offline-First Híbrida**. Ele foi desenhado para integrar-se perfeitamente ao servidor de gerenciamento de emissora [**NaxServer**](https://github.com/BrunoCardosoFS/NaxServer), mas também para funcionar de forma **100% autônoma** caso o servidor caia, a rede local sofra interrupções ou a emissora opte por utilizá-lo sem servidor.

---

## 🔄 Dinâmica Servidor vs. Operação Local (`data/`)

```mermaid
sequenceDiagram
    participant Server as NaxServer (API REST)
    participant Flow as NaxStudio Flow
    participant LocalData as Pasta Local (Flow/data/)

    Flow->>Server: Solicita Catálogo e Blocos de Programação
    alt Servidor Online
        Server-->>Flow: Retorna catalog + blocos atualizados
        Flow->>LocalData: Faz merge não-destrutivo e salva em data/blocks/ e catalog.json
    else Servidor Offline ou Erro de Rede
        Flow->>LocalData: Verifica existência do bloco em data/blocks/
        alt Bloco existe localmente
            LocalData-->>Flow: Carrega bloco salvo localmente
        else Bloco não existe
            Flow->>LocalData: Cria e salva blocos vazios para operação local
        end
    end
```

### Regras Fundamentais de Sincronização de Blocos

1. **Espelhamento Local Contínuo**:
   - Conectado ou não ao `NaxServer`, o Flow sempre cria e mantém arquivos de programação locais em `Flow/data/blocks/`.
   - Tudo o que é recebido do servidor é imediatamente persistido localmente para garantir que uma queda de servidor no meio da programação seja imperceptível para a transmissão no ar.

2. **Isolamento das Edições Locais no Flow**:
   - Quando um locutor ou operador altera um bloco dentro do Flow (ex.: adiciona uma música extra, remove uma faixa ou reordena itens), essa alteração **não é enviada** de volta para o banco de dados do `NaxServer`. Ela é salva exclusivamente no arquivo local daquele computador (`data/blocks/`).

3. **Merge Não-Destrutivo ao Receber Atualizações do Servidor**:
   - Se o departamento comercial ou artístico atualizar um bloco no `NaxServer`, o Flow recebe a atualização e a aplica **preservando as modificações locais já feitas no estúdio**.
   - *Exemplo*: Se o operador inseriu manualmente uma música na posição 3 do bloco musical no Flow e o servidor enviou uma atualização daquele bloco, a música inserida localmente permanece naquela mesma posição, evitando quebras na programação ao vivo.

4. **Opção "Restaurar Bloco"**:
   - Caso o operador deseje descartar todas as modificações locais feitas em um bloco específico no Flow, existe a ação explícita de **Restaurar Bloco**, que apaga os overrides locais daquele bloco e força a ressincronização exata com o estado atual do `NaxServer`.

---

## 🗃️ Armazenamento Local de Blocos (`data/blocks/aaaa.db` e `templates/`)

Para suportar operação 24/7 com consultas rápidas por data/horário e crescimento controlado do banco, a programação de blocos é persistida em **SQLite particionado por ano** (`Flow/data/blocks/<aaaa>.db`) combinado com **modelos de programação em JSON** (`Flow/data/blocks/templates/`).

### Estrutura de Diretórios e Modelos (`templates/`)

```text
data/blocks/
├── templates/
│   ├── 1.json        # Domingo (opcional)
│   ├── 2.json        # Segunda-feira (opcional)
│   ├── ...
│   ├── 7.json        # Sábado (opcional)
│   └── default.json  # Modelo padrão (criado no bootstrap com 48 blocos de 30 min)
├── 2026.db           # Blocos e inserções do ano de 2026
└── 2027.db           # Blocos e inserções do ano de 2027
```

- **Convenção de dias da semana**: `1 = Domingo`, `2 = Segunda-feira`, `3 = Terça-feira`, `4 = Quarta-feira`, `5 = Quinta-feira`, `6 = Sexta-feira`, `7 = Sábado`.
- **Criação e carregamento sob demanda**:
  1. Em produção, `BlockRepository` é executado exclusivamente dentro de uma `QThread` dedicada (`BlockStorageWorker`), evitando qualquer bloqueio de I/O na thread de interface e áudio; quando há falhas transitórias de gravação, `PlaylistBlockSync` retém snapshots em memória e executa retentativas com *backoff* exponencial.
  2. `BlockRepository::loadBlocksWindow(...)` e `loadNextBlocksAfter(...)` (com filtro de faixa horária e cache de templates validado por `mtime`/tamanho) combinam os blocos já salvos em `data/blocks/<aaaa>.db` para a data solicitada com os slots do template (`templates/<1-7>.json` → `templates/default.json` → fallback programático de **48 blocos de 30 min**).
  3. Se o bloco do horário já existe no SQLite, ele é reutilizado com todas as suas inserções e edições locais; se ainda não existe, apenas os blocos necessários para compor a janela visível são instanciados e gravados em `aaaa.db` numa transação (atravessando viradas de dia e de ano automaticamente).
  4. **Ciclo de vida automático de conexões anuais (`closeYearsExcept`)**: somente os arquivos `<aaaa>.db` de anos que possuem blocos abertos na Playlist (ou gravações pendentes/em voo) permanecem abertos; ao sair o último bloco de um ano antigo, o banco correspondente recebe `PRAGMA wal_checkpoint(TRUNCATE);` e é fechado automaticamente.
  5. O método legado `BlockRepository::loadOrCreateDay(date)` permanece disponível para carga integral do dia quando necessário.
- **Bootstrap seguro**: Na primeira execução, `DataBootstrap::initialize()` cria `data/blocks/templates/` e grava `default.json` (48 blocos vazios de 30 min) **somente se o arquivo ainda não existir**.

### Schema SQLite (`blocks` e `insertions`)

Os bancos `aaaa.db` utilizam `PRAGMA foreign_keys = ON`, `PRAGMA journal_mode = WAL`, `PRAGMA synchronous = NORMAL` e `PRAGMA user_version = 1`.

1. **Tabela `blocks`**:
   - `id` (`TEXT PRIMARY KEY`, UUID), `block_date` (`YYYY-MM-DD`), `block_time` (`HH:mm`), `title`, `origin` (`'server' | 'manual' | 'template'`), `server_block_id`, `is_locally_modified`, `created_at`, `updated_at`.
2. **Tabela `insertions`**:
   - `id` (`TEXT PRIMARY KEY`, UUID do `PlaylistItem`), `block_id` (`FK -> blocks(id) ON DELETE CASCADE`), `section` (`'commercial' | 'music'`), `position` (`INTEGER`, ordem `0..N-1` dentro da seção), `item_type` (`'media' | 'command'`), `media_type`, `title`, `path`, `command_type`, `command_id`, `duration_ms`.
   - **Mixagem por inserção**: `has_custom_mix` + pontos de corte, mixagem, fade e envelope (`start_point_ms`, `end_point_ms`, `mix_start_ms`, `mix_end_ms`, `fade_in_end_ms`, `fade_out_start_ms`, `start_volume`, `end_volume`, `vol_up_start_ms`, `vol_up_end_ms`, `vol_down_start_ms`, `vol_down_end_ms`).
   - **Origem e preparo para M17/M18**: `origin` (`'server' | 'manual' | 'template'`), `server_insertion_id`, `author`, `is_locally_modified` e `is_removed` (*soft-delete*).
   - **Regras de remoção**: Itens com origem `'manual'` ou `'template'` são removidos fisicamente; itens com origem `'server'` sofrem *soft-delete* (`is_removed = 1`, `is_locally_modified = 1`) para que o futuro merge não-destrutivo (M18) respeite remoções locais.
   - **Sem estado transitório de execução**: O banco armazena somente a grade programada — status como `Playing`, `Mixing` ou `Finished` não são gravados na tabela de inserções (ao abrir a programação, todos os itens carregam como `Default`; a auditoria de execução pertence ao M17).

### Referência Portável de Mídias (`catalog://<folderId>/<arquivo>`)

- Mídias arrastadas do Catálogo para a Playlist (e opcionalmente nos modelos JSON) armazenam o caminho no formato simbólico `catalog://<folderId>/<arquivo>` (ex.: `catalog://dance/Musica.mp3`).
- O mesmo campo `path` continua aceitando caminhos absolutos tradicionais para mídias fora do catálogo.
- O `MediaPathResolver::resolveMediaFile()` identifica o prefixo `catalog://`, localiza a pasta pelo `id` em `catalog.json` e aplica automaticamente a cascata `path` primário -> `mirrorPaths` (e, futuramente no M18, streaming via `NaxServer`), tornando os blocos 100% portáveis entre Windows, Linux e estações com espelhos locais diferentes.

---

## 🎵 Resolução de Arquivos de Mídia em Cascata (Rede e Espelho Local)

O `NaxServer` também atua como servidor de arquivos na rede local, permitindo que qualquer computador na mesma rede execute o Flow sem precisar ter todo o acervo musical duplicado localmente. Ao mesmo tempo, computadores de estúdio principal podem manter um espelho local do acervo para máxima segurança.

### Estrutura das Pastas no `catalog.json`

O arquivo `data/catalog.json` possui um objeto raiz `{ "version": 1, "folders": [ ... ] }`. Cada pasta cadastrada dentro de `folders` contém:
- `id`: Identificador único da pasta na API do `NaxServer`.
- `title`: Nome de exibição da pasta (ex.: `"Pop Nacional"`, `"Vinhetas Hora Certa"`).
- `path`: Caminho primário no sistema de arquivos (opcional em pastas virtuais do tipo `"command"` ou quando apenas caminhos espelho estão configurados).
- `mirrorPath` *(string opcional)* e/ou `mirrorPaths` *(array de strings opcional)*: Caminhos alternativos inline na máquina local caso o computador possua um ou mais espelhos do acervo em outro disco ou diretório. O `CatalogRepository` lê ambos os campos em ordem, ignorando entradas vazias e removendo duplicatas.
- `type`: Categoria semântica da mídia (`"jingle"`, `"music"`, `"commercial"`, `"other"`, `"command"`).
- `items`: Array de itens inline *(utilizado por pastas virtuais `"type": "command"`)*.

### Ordem de Busca ao Carregar uma Mídia

A resolução em cascata atua em dois níveis complementares:

```mermaid
flowchart LR
    A["Solicitação de Mídia"] --> B{"Existe no path primário?"}
    B -- Sim --> E["Carrega do disco local (path)"]
    B -- Não --> C{"Existe nos mirrorPaths locais?"}
    C -- Sim --> F["Carrega do primeiro espelho válido"]
    C -- Não --> D["(M18) Carrega/Stream via NaxServer API"]
```

1. **No Catálogo (`FolderListModel` e `CatalogScanner`) — Cascata por Diretório**:
   - O `MediaPathResolver::resolveFolderDirectory()` avalia o `path` primário e, caso não exista ou esteja inacessível, percorre `mirrorPaths[0]`, `mirrorPaths[1]`, ... até encontrar o primeiro diretório acessível para listagem local ou busca global.
   - O caminho efetivo resolvido é refletido no `FolderListModel` (incluindo indicação de `(Espelho local)` ou `Caminho indisponível` no tooltip da pasta).
2. **Na Reprodução e Edição (`MediaPathResolver` + `PlaylistManager` + `PlaylistListModel` + `MixEditor`) — Fallback por Arquivo**:
   - Quando um item de mídia já está na Playlist ou é aberto no `MixEditor` e seu arquivo no `path` original não está acessível (por exemplo, queda de compartilhamento de rede), `MediaPathResolver::resolveMediaFile()` preserva o subcaminho relativo da pasta correspondente no catálogo e tenta os diretórios candidatos (`path` → `mirrorPaths[0]` → ...) em ordem de prioridade.
   - Isso permite que `PlaylistManager` (reprodução e pré-carregamento), `PlaylistListModel` (probe de duração) e `MixEditor` (extração de forma de onda e pré-escuta) continuem operando transparentemente pelo espelho local.
3. **3ª Tentativa (`NaxServer` via Rede — previsto no marco M18)**:
   - Caso nenhum diretório local possua o arquivo (`found == false`), o fluxo ficará preparado para buscar o arquivo diretamente na API do `NaxServer` utilizando o `id` da pasta + identificador/nome do arquivo.

---

## 🎚️ Hierarquia de Metadados de Mixagem (`musica.mp3.json` vs. Inserção)

Os pontos de mixagem e automação de volume (`startPoint`, `endPoint`, `mixStart`, `mixEnd`, `fadeInEndPoint`, `fadeOutStartPoint` e envelopes de volume) possuem duas origens possíveis:

### 1. Metadados Específicos da Inserção (Maior Prioridade)
- Quando alguém prepara uma programação no `NaxServer` ou ajusta um item específico na Playlist do Flow, pode definir uma mixagem exclusiva para **aquela inserção** (por exemplo, fazer uma música terminar mais cedo apenas naquele bloco específico).
- Quando o operador escolhe **"Salvar somente para esta inserção"** no `MixEditor`, os dados ficam gravados apenas no registro daquela inserção dentro do bloco local da playlist.

### 2. Arquivo JSON Irmão / Sidecar Global (`musica.mp3.json`)
- Caso a inserção não possua metadados específicos preparados, o Flow utiliza os metadados globais daquela mídia.
- Toda mídia cadastrada possui um arquivo JSON irmão na mesma pasta, seguindo rigorosamente a convenção de nomenclatura:
  - Arquivo de áudio: `musica.mp3`
  - Arquivo de metadados irmão: `musica.mp3.json`
- Quando o operador escolhe **"Salvar globalmente"** no `MixEditor`, o Flow atualiza (ou cria) o arquivo `musica.mp3.json` ao lado do arquivo de áudio, tornando aquela mixagem o padrão para todas as futuras execuções daquela faixa.
- **Portabilidade**: Ao copiar uma pasta de músicas juntamente com seus arquivos `.mp3.json` para outro computador ou backup, toda a mixagem acompanha os arquivos sem depender de banco de dados externo, funcionando tanto conectado quanto em modo 100% offline.

---

## 👤 Escopo de Armazenamento dos Perfis e Cartucheira

Diferente do catálogo e da grade de programação, os **Perfis de Usuário/Programa** e suas respectivas **Cartucheiras (`CartWall`)** são estritamente locais à instalação do Flow:
- Ficam armazenados em `Flow/data/profiles/<perfil>.json`.
- **Não** são enviados nem sincronizados com o `NaxServer`.
- Cada perfil armazena suas permissões (Administrador ou Operador/Programa) e a lista completa de cartuchos configurados para aquele locutor ou programa.

---

## 📜 Sincronização Acumulada de Logs de Programação (Padrão *Outbox*)

Enquanto os logs técnicos do programa (inicialização de módulos, erros e status de conexão) são gravados apenas localmente em arquivos `.txt`, os **Logs de Programação/Execução** possuem sincronização garantida com o `NaxServer`:

1. **Gravação Local Imediata (SQLite `.db`)**: Assim que um áudio é executado, o evento é gravado localmente contendo:
   - Data e hora exata da reprodução.
   - Tipo de execução (**Automática** ou **Mecânica/Manual**).
   - Autor da inserção (**usuário do servidor** se veio da programação remota, ou **perfil local do Flow** se adicionado no estúdio).
   - **ID da inserção no servidor** (permitindo ao `NaxServer` conciliar e comprovar automaticamente se um comercial agendado para determinada data e horário foi irradiado).
2. **Envio e Retentativa em Lote**: O Flow envia os novos registros ao `NaxServer`. Se houver falha de comunicação, os registros permanecem marcados como pendentes no banco SQLite local e, na próxima tentativa bem-sucedida, o Flow transmite todo o histórico acumulado na ordem cronológica.

