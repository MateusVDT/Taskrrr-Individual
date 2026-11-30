<div align="center">

# ⏱️ Taskrrr Individual

**Suivi de temps personnel pour Windows.** Saisissez vos heures par tâche, relisez votre journée et visualisez en graphiques où votre temps est vraiment passé.

![Plateforme](https://img.shields.io/badge/plateforme-Windows-0078D6?logo=windows&logoColor=white)
![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus&logoColor=white)
![SQLite](https://img.shields.io/badge/base-SQLite-003B57?logo=sqlite&logoColor=white)
![Dear ImGui](https://img.shields.io/badge/interface-Dear%20ImGui-7A5BD0)
![Langues](https://img.shields.io/badge/langues-EN%20%7C%20FR%20%7C%20PT--BR-2EA44F)

[English](README.md) · **Français** · [Português (Brasil)](README.pt-BR.md)

</div>

---

## ✨ Pourquoi Taskrrr ?

La plupart des outils de suivi du temps exigent un navigateur, un compte et le cloud. Taskrrr est un petit programme natif qui vit dans la **zone de notification**, garde tout dans **un seul fichier SQLite à côté de l'exécutable**, et répond dès que vous en avez besoin : un clic, vous démarrez le chronomètre, puis vous reprenez le travail.

## 🚀 Fonctionnalités

- **⏲️ Chronomètre en direct** par tâche. Il survit aux redémarrages : vous ne perdez jamais une session.
- **✍️ Saisie manuelle** avec date, début, fin et remarque, au format `JJ/MM/AAAA` et `HH:MM`.
- **🔁 Interruptions** enregistrées en un clic. Choisissez le motif, l'équipe demandeuse et un détail. Reprenez ensuite le travail sur la même tâche.
- **🗂️ Tâches avec codes lisibles.** Chaque tâche reçoit un code comme `#A00001`, une priorité de *0 - Immédiate* à *9 - Annulée*, et un statut.
- **📅 Révision quotidienne.** Compare le temps travaillé à votre horaire hebdomadaire et signale les trous, les doublons, les chevauchements et les heures supplémentaires. Une chronologie visuelle de la journée est incluse.
- **📊 Rapports et graphiques.** Activités, interruptions et demandeurs, en camembert, anneau, gaufre ou barres. Exportez le tout en **PDF** multipage.
- **🎨 16 thèmes et 13 palettes de graphiques**, dont une palette à fort contraste pour le daltonisme et une palette en nuances de gris pour l'impression.
- **🌍 Trois langues :** Français, English et Português (Brasil). Changez-la immédiatement dans *Paramètres*.
- **🪶 Léger :** pas d'installeur, pas de DLL, pas d'Internet, et processeur à 0 % au repos.

## 🖥️ Fonctionnement

| Où | Que faire |
|---|---|
| **Icône de notification** | Cliquez pour ouvrir la fenêtre rapide dans le coin inférieur droit de l'écran. L'icône s'anime toutes les 10 secondes pendant qu'un chronomètre tourne. |
| **Fenêtre rapide** | Onglet *Chronomètre* : démarrer, interrompre, reprendre ou terminer. Onglet *Manuel* : ajouter un bloc déjà terminé. |
| **Gestionnaire** | *Heures* (filtrer et modifier), *Tâches*, *Révision*, *Rapports* et *Paramètres*. |

Fermer ou réduire la fenêtre la masque simplement dans la zone de notification. Utilisez **Quitter** dans la fenêtre rapide pour fermer le programme.

## 📦 Démarrage

### Prérequis

- Windows 10 ou 11 (64 bits)
- [Code::Blocks](https://www.codeblocks.org/) avec une chaîne GCC (MinGW-w64 ; testé avec GCC 15.2.0)
- Dear ImGui 1.92.x (`libs/imgui`) et l'amalgamation SQLite (`libs/sqlite`)

### Compilation

1. Ouvrez `TaskrrrIndividual.cbp` dans Code::Blocks.
2. Sélectionnez la cible **Release**.
3. Lancez **Build > Rebuild** (`Ctrl+F11`).
4. Lancez `bin/Release/TaskrrrIndividual.exe`.

Au premier lancement, `TaskrrrIndividual.ini` et `horas.db` sont créés à côté de l'exécutable. Les traductions sont intégrées au programme : il fonctionne avec l'exécutable seul.

## 🌍 Langues

Les traductions sont des fichiers texte dans le dossier `lang` du projet et sont intégrées au programme. Pour les personnaliser sans recompiler, copiez le dossier `lang` à côté de l'exécutable : les fichiers trouvés là sont prioritaires.

| Fichier | Langue |
|---|---|
| `pt-BR.txt` | Português (Brasil), langue d'origine |
| `en.txt` | English |
| `fr.txt` | Français |

Chaque ligne est `texte original = traduction`, le texte portugais servant de clé. Les lignes commençant par `#` sont des commentaires. Pour ajouter ou corriger une traduction, modifiez le fichier et rouvrez le programme.

Choisissez la langue dans **Gestionnaire > Paramètres > Apparence > Langue**. *Automatique* suit la langue d'affichage de Windows et utilise l'anglais pour les autres langues. **Paramètres > Informations** indique la langue utilisée et le fichier dont elle provient.

## ⚙️ Configuration (`TaskrrrIndividual.ini`)

| Section | Clé | Défaut | Signification |
|---|---|---|---|
| `[Database]` | `File` | `horas.db` | Fichier de la base (relatif à l'exécutable, ou absolu) |
| `[Pessoa]` | `ID` | `1` | Votre identifiant de personne. Défini uniquement dans l'INI, non modifiable à l'écran |
| `[Window]` | `Width`, `Height`, `StartHidden` | `560`, `640`, `0` | Taille de la fenêtre rapide et démarrage masqué |
| `[Manager]` | `Width`, `Height` | `1100`, `680` | Taille du Gestionnaire |
| `[Defaults]` | `Solicitante` | *(vide)* | Dernier demandeur utilisé |
| `[Appearance]` | `Theme` | `padrao` | Identifiant du thème |
| `[Charts]` | `ColorScheme` | `vibrante` | Identifiant de la palette des graphiques |
| `[Language]` | `Code` | `auto` | `auto`, `pt-BR`, `en` ou `fr` |
| `[Tasks]` | `HideClosed` | `1` | Masquer par défaut les tâches terminées et annulées |
| `[Horarios]` | `Seg` … `Dom` | `1|07:00-11:45|13:00-17:00` | Horaire hebdomadaire : `1` = jour travaillé, `0` = congé |
| `[Review]` | `GapMinutes` | `5` | Tolérance (1 à 120 minutes) avant de signaler un trou ou une heure supplémentaire |

La plupart de ces options sont aussi dans **Paramètres** : il est rarement nécessaire de modifier l'INI à la main.

## 💾 Vos données

- Tout est stocké dans **un seul fichier SQLite** (`horas.db`). Copiez-le pour sauvegarder, ou gardez-le dans un dossier synchronisé.
- La base utilise volontairement le mode de journal par défaut : elle reste sûre sur des clés USB et dans des dossiers synchronisés.
- Les dates sont stockées au format texte ISO (`AAAA-MM-JJ`) et les heures au format `HH:MM`.

## 🔄 Venant de *HorasApp*

Le programme a été renommé Taskrrr Individual, et le nom de l'exécutable détermine le nom de l'INI. Pour conserver vos données, renommez `HorasApp.ini` en `TaskrrrIndividual.ini` et pointez `[Database] File` vers votre fichier `.db` existant.

## 🗺️ Structure du projet

```
TaskrrrIndividual.cbp   Projet Code::Blocks
src/                    Sources C++17 (interface, base, rapports, PDF, notification, langue)
res/                    Icônes et ressources Windows
lang/                   Fichiers de traduction (pt-BR, en, fr)
libs/                   Dear ImGui et SQLite (tiers)
```

## 🤝 Contribuer

Les rapports de bogue et les idées sont les bienvenus. Gardez des modifications ciblées, respectez le style existant, et tenez les trois fichiers de langue synchronisés lorsque vous ajoutez un texte.

<div align="center">

Fait pour celles et ceux qui veulent savoir où sont passées leurs heures. ⏱️

</div>
