<div align="center">

# ⏱️ Taskrrr Individual

**Controle de horas pessoal para Windows.** Registre suas horas por tarefa, revise o seu dia e veja em gráficos para onde o seu tempo realmente foi.

![Plataforma](https://img.shields.io/badge/plataforma-Windows-0078D6?logo=windows&logoColor=white)
![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus&logoColor=white)
![SQLite](https://img.shields.io/badge/banco-SQLite-003B57?logo=sqlite&logoColor=white)
![Dear ImGui](https://img.shields.io/badge/interface-Dear%20ImGui-7A5BD0)
![Idiomas](https://img.shields.io/badge/idiomas-EN%20%7C%20FR%20%7C%20PT--BR-2EA44F)

[English](README.md) · [Français](README.fr.md) · **Português (Brasil)**

</div>

---

## ✨ Por que o Taskrrr?

A maioria dos controladores de tempo exige navegador, conta e nuvem. O Taskrrr é um programa nativo e pequeno que fica na **bandeja do sistema**, guarda tudo em **um único arquivo SQLite ao lado do executável** e está pronto no momento em que você precisa: um clique, inicie o cronômetro e volte ao trabalho.

## 🚀 Recursos

- **⏲️ Cronômetro ao vivo** por tarefa. Ele sobrevive a reinicializações, então você nunca perde uma sessão.
- **✍️ Registro manual** com data, início, fim e observação, digitados como `DD/MM/AAAA` e `HH:MM`.
- **🔁 Interrupções** registradas em um clique. Escolha o motivo, o time solicitante e um detalhe. Depois retome o trabalho na mesma tarefa.
- **🗂️ Tarefas com códigos legíveis.** Cada tarefa recebe um código como `#A00001`, uma prioridade de *0 - Imediata* a *9 - Cancelada* e um status.
- **📅 Revisão diária.** Compara o que você trabalhou com o seu gabarito semanal e avisa sobre espaços sem registro, duplicidades, sobreposições e horas extras. Inclui uma linha do tempo visual do dia.
- **📊 Relatórios e gráficos.** Atividades, interrupções e solicitantes em gráficos de pizza, rosca, waffle ou barras. Exporte tudo para um **PDF** com várias páginas.
- **🎨 16 temas e 13 paletas de gráficos**, incluindo uma de alto contraste para daltonismo e uma em tons de cinza para impressão.
- **🌍 Três idiomas:** português (Brasil), English e Français. Troque na hora em *Configurações*.
- **🪶 Leve:** sem instalador, sem DLL, sem internet, e uso de CPU parado em 0%.

## 🖥️ Como funciona

| Onde | O que fazer |
|---|---|
| **Ícone na bandeja** | Clique para abrir a janela rápida no canto inferior direito da tela. O ícone anima a cada 10 segundos enquanto um cronômetro estiver contando. |
| **Janela rápida** | Aba *Cronômetro*: iniciar, interromper, retomar ou encerrar. Aba *Manual*: lançar um bloco já concluído. |
| **Gerenciador** | *Horas* (filtrar e editar), *Tarefas*, *Revisão*, *Relatórios* e *Configurações*. |

Fechar ou minimizar a janela apenas a esconde na bandeja. Use **Sair** na janela rápida para encerrar o programa.

## 📦 Primeiros passos

### Requisitos

- Windows 10 ou 11 (64 bits)
- [Code::Blocks](https://www.codeblocks.org/) com toolchain GCC (MinGW-w64; testado com GCC 15.2.0)
- Dear ImGui 1.92.x (`libs/imgui`) e o amalgamation do SQLite (`libs/sqlite`)

### Compilar

1. Abra `TaskrrrIndividual.cbp` no Code::Blocks.
2. Selecione o alvo **Release**.
3. Execute **Build > Rebuild** (`Ctrl+F11`).
4. Execute `bin/Release/TaskrrrIndividual.exe`.

Na primeira execução são criados `TaskrrrIndividual.ini` e `horas.db` ao lado do executável. As traduções ficam embutidas no programa, então ele funciona só com o executável.

## 🌍 Idiomas

As traduções ficam em arquivos de texto na pasta `lang` do projeto e são embutidas no programa. Para personalizá-las sem recompilar, copie a pasta `lang` ao lado do executável: os arquivos encontrados ali têm prioridade.

| Arquivo | Idioma |
|---|---|
| `pt-BR.txt` | Português (Brasil), idioma de origem |
| `en.txt` | English |
| `fr.txt` | Français |

Cada linha é `texto original = tradução`, usando o texto em português como chave. Linhas que começam com `#` são comentários. Para criar ou corrigir uma tradução, edite o arquivo e reabra o programa.

Escolha o idioma em **Gerenciador > Configurações > Aparência > Idioma**. *Automático* segue o idioma de exibição do Windows e usa inglês para qualquer outro idioma. Em **Configurações > Informações** aparece o idioma em uso e de onde o arquivo foi lido.

## ⚙️ Configuração (`TaskrrrIndividual.ini`)

| Seção | Chave | Padrão | Significado |
|---|---|---|---|
| `[Database]` | `File` | `horas.db` | Arquivo do banco (relativo ao executável, ou absoluto) |
| `[Pessoa]` | `ID` | `1` | ID da sua pessoa. Definido somente pelo INI, não é editável na tela |
| `[Window]` | `Width`, `Height`, `StartHidden` | `560`, `640`, `0` | Tamanho da janela rápida e início oculto |
| `[Manager]` | `Width`, `Height` | `1100`, `680` | Tamanho do Gerenciador |
| `[Defaults]` | `Solicitante` | *(vazio)* | Último solicitante usado |
| `[Appearance]` | `Theme` | `padrao` | Identificador do tema |
| `[Charts]` | `ColorScheme` | `vibrante` | Identificador da paleta de gráficos |
| `[Language]` | `Code` | `auto` | `auto`, `pt-BR`, `en` ou `fr` |
| `[Tasks]` | `HideClosed` | `1` | Ocultar tarefas concluídas e canceladas por padrão |
| `[Horarios]` | `Seg` … `Dom` | `1|07:00-11:45|13:00-17:00` | Gabarito semanal: `1` = dia útil, `0` = folga |
| `[Review]` | `GapMinutes` | `5` | Tolerância (1 a 120 minutos) antes de avisar um espaço ou hora extra |

A maioria dessas opções também está na aba **Configurações**, então raramente é preciso editar o INI à mão.

## 💾 Seus dados

- Tudo fica em **um único arquivo SQLite** (`horas.db`). Copie-o para fazer backup, ou mantenha-o em uma pasta sincronizada.
- O banco usa o modo de journal padrão de propósito: ele continua seguro em pendrives e pastas sincronizadas.
- Datas são guardadas em texto ISO (`AAAA-MM-DD`) e horários como `HH:MM`.

## 🔄 Vindo do *HorasApp*

O programa foi renomeado para Taskrrr Individual, e o nome do executável define o nome do INI. Para manter seus dados, renomeie `HorasApp.ini` para `TaskrrrIndividual.ini` e aponte `[Database] File` para o seu arquivo `.db` existente.

## 🗺️ Estrutura do projeto

```
TaskrrrIndividual.cbp   Projeto do Code::Blocks
src/                    Código-fonte C++17 (interface, banco, relatórios, PDF, bandeja, idioma)
res/                    Ícones e recursos do Windows
lang/                   Arquivos de tradução (pt-BR, en, fr)
libs/                   Dear ImGui e SQLite (terceiros)
```

## 🤝 Contribuir

Relatos de erro e sugestões são bem-vindos. Mantenha as mudanças focadas, siga o estilo do código existente e mantenha os três arquivos de idioma sincronizados ao criar um texto novo.

<div align="center">

Feito para quem quer saber para onde foram as suas horas. ⏱️

</div>
