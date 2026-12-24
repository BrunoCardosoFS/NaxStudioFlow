# Perfis e Configurações

O **NaxStudio Flow** oferece gerenciamento de perfis operacionais e uma central de configurações locais da estação para adaptar o comportamento do software à rotina de cada emissora.

---

## 👤 Sistema de Perfis (`data/profiles/`)

Cada emissora organiza sua operação de maneira própria — algumas separam o ambiente por **locutor/operador**, outras por **programa da grade**. O seletor de perfis (`selectProfile`) na barra superior (`DockTop`) gerencia essa separação.

### Características dos Perfis
- **Armazenamento Local**: Cada perfil possui seu próprio arquivo JSON dentro de `Flow/data/profiles/<id-do-perfil>.json`.
- **Vínculo com a Cartucheira**: Os cartuchos da `CartWall` pertencem ao perfil. Quando um locutor seleciona seu perfil no topo da janela, a cartucheira carrega imediatamente os efeitos, trilhas e vinhetas daquele perfil.
- **Níveis de Permissão**:
  - **Perfil Administrador**: Possui acesso completo à janela de Configurações (`btnSettings`), mapeamento de caminhos do catálogo, configuração de placas de áudio, parâmetros do `NaxServer` e criação/edição de outros perfis.
  - **Perfil Operador / Programa**: Focado na operação de estúdio (Playlist, Catálogo, Cartucheira e MixEditor), com bloqueio de alterações nas configurações críticas do sistema.

---

## ⚙️ Janela de Configurações (`btnSettings`)

Acionada pelo botão de engrenagem no `DockTop`, abre uma janela **não-modal** (instância única, permitindo continuar operando a Playlist e a Cartucheira ao vivo) com menu vertical à esquerda dividido em **7 seções**. As preferências da estação são persistidas em formato JSON em `Flow/data/config/settings.json` (via gravação atômica com `QSaveFile`), enquanto o mapeamento de pastas e caminhos espelho é salvo em `Flow/data/catalog.json`:

1. **Geral**:
   - Seleção de idioma da interface (`Automático`, `pt_BR`, `en_US`) com aviso de reinício quando alterado.
   - Modo de inicialização da janela (`Maximizado`, `Tela cheia`, `Janela normal`).
   - Confirmação antes de fechar enquanto a Playlist estiver reproduzindo no ar.
   - Visualização do diretório `data/` ativo com atalho para abrir no gerenciador de arquivos.
2. **Áudio**:
   - Seleção da placa de som (`QMediaDevices::audioOutputs()`) para **Playlist (Principal)** (aplicada imediatamente aos 3 players do `PlaylistManager`), **Cartucheira** (persistida para M12/M13) e **Pré-escuta (CUE)** (aplicada imediatamente ao `MixEditor`, preparada para o Catálogo em M13), preservando dispositivos temporariamente desconectados.
   - Tempos de fade da Playlist ao avançar manualmente (`Next`, padrão `500 ms`) e ao parar (`Stop`, padrão `1500 ms`).
3. **Catálogo**:
   - Gerenciamento completo (adicionar, editar e remover) de pastas de mídia em `data/catalog.json`, protegendo o `id` de pastas já salvas para manter válidas as URIs `catalog://<folderId>/<arquivo>` e preservando pastas virtuais de Comandos.
   - Configuração e ordenação de caminhos espelho locais (*mirror paths*) por pasta.
4. **Playlist**:
   - **Blocos futuros carregados simultaneamente** (padrão: `4` blocos, faixa `4..24`).
   - **Histórico de inserções finalizadas** (padrão: `10` inserções, faixa `0..200`, contabilizando apenas mídias e comandos).
   - Aplicado imediatamente à Playlist aberta ao salvar/aplicar configurações.
5. **Servidor** *(ToDo — M18)*:
   - Endereço da API REST do `NaxServer`, credenciais da estação, intervalo de sincronização e status de conexão.
6. **Atalhos** *(ToDo — M19)*:
   - Mapeamento de teclas rápidas para transporte da Playlist, Hora Certa e disparo de cartuchos.
7. **Integrações** *(ToDo — M19 / M20 / M21)*:
   - Configurações de **Hora Certa**, **Exportação RDS / Streaming Online (`.txt`)** e **OBS Studio (WebSocket)**.

### Estrutura de `data/config/settings.json`

```json
{
  "version": 1,
  "general": {
    "language": "",
    "startupMode": "maximized",
    "confirmOnCloseWhilePlaying": true
  },
  "audio": {
    "playlistDevice": { "id": "", "description": "" },
    "cartWallDevice": { "id": "", "description": "" },
    "cueDevice": { "id": "", "description": "" },
    "manualNextFadeMs": 500,
    "stopFadeMs": 1500
  },
  "playlist": {
    "futureBlocksCount": 4,
    "finishedHistoryCount": 10
  },
  "server": {
    "enabled": false,
    "baseUrl": "",
    "stationId": "",
    "syncIntervalSeconds": 60
  }
}
```

