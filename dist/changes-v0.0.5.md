## Resumo das alterações

### Abrir Programação, Configurações de Playlist e Interface
- **Janela Abrir Programação**: novo botão e janela na interface principal para escolher data, horário e quantidade de blocos a carregar diretamente na playlist.
- **Configurações de Playlist**: nova seção ativa na janela de configurações para definir quantos blocos futuros são mantidos carregados simultaneamente e o limite de itens finalizados exibidos no histórico.
- **Carregamento em segundo plano e relógio ao vivo**: a abertura inicial da programação agora acontece sem travar a interface, alterações nas configurações de playlist passam a valer imediatamente e os horários estimados da programação são atualizados a cada segundo.

### Janela Dinâmica, Armazenamento Sob Demanda e Sincronização
- **Carregamento e criação de blocos sob demanda**: os blocos da programação passam a ser criados a partir dos modelos e salvos localmente apenas quando necessário, com operações de leitura e gravação em segundo plano para manter a interface responsiva mesmo em trocas de dia ou de ano.
- **Leitura de duração de áudio otimizada**: o cálculo de duração das mídias agora roda em fila dedicada em segundo plano com reaproveitamento dos resultados em cache.
- **Janela deslizante, histórico e estimativa pelo relógio real**: suporte a janela contínua com no mínimo 4 blocos futuros carregados, reposição automática conforme a reprodução avança, remoção automática de itens antigos excedentes (contabilizando apenas mídias e comandos, sem perder as edições do bloco em andamento), atualização dos horários estimados com base no relógio real, tratamento correto do fim de transições sobrepostas (*crossfade*) e salvamento seguro com novas tentativas em caso de falha ou ao encerrar o aplicativo.

### Testes, Traduções, Build e Documentação
- **Testes automatizados**: nova bateria de testes cobrindo criação sob demanda, viradas de dia e ano, busca pelo horário mais próximo, limpeza de histórico, sincronização em segundo plano, estabilidade em operação contínua de 48 horas, estimativas em tempo real e a nova página de configurações de playlist.
- **Traduções**: adição dos textos em português (Brasil) e inglês para a janela Abrir Programação, a seção de configurações de playlist e as novas ações da tela principal.
- **Padronização e documentação**: padronização das quebras de linha dos arquivos do repositório, conclusão da etapa de carregamento dinâmico da playlist no roadmap e atualização dos guias de armazenamento, playlist e configurações.
