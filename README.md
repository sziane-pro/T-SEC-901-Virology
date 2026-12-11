# s0P0wn3d — plateforme C2 pédagogique

> **Projet scolaire — laboratoire isolé uniquement.**
> Ce dépôt contient un implant et un contrôleur de type *command and control*,
> développés dans le cadre du module **T-SEC-901 Virology**. Ils ne doivent être
> exécutés que sur des machines virtuelles dédiées, sans accès au réseau de
> production. Toute utilisation hors de ce cadre est contraire à l'intention du
> projet et à la loi.

---

## Sommaire

1. [Architecture](#architecture)
2. [Fonctionnalités](#fonctionnalités)
3. [Prérequis](#prérequis)
4. [Installation](#installation)
5. [Configuration](#configuration)
6. [Utilisation](#utilisation)
7. [Commandes de l'implant](#commandes-de-limplant)
8. [Laboratoire](#laboratoire)
9. [MITRE ATT&CK](#mitre-attck)
10. [Blue Team](#blue-team)
11. [Limitations](#limitations)
12. [Faiblesses connues](#faiblesses-connues)
13. [Sources](#sources)

---

## Architecture

```
        Hôte (contrôleur)                          VM Windows (implant)
┌──────────────────────────────┐          ┌──────────────────────────────┐
│  controller/  (Flask)        │          │  sopown3d_implant.exe        │
│   ├── network.py   transport │◄────────►│   ├── network.cpp   WinHTTP  │
│   ├── commands.py  métier    │  HTTP    │   ├── beacon.cpp    boucle   │
│   ├── clients.py   sessions  │  JSON    │   ├── commands_*.cpp         │
│   ├── protocol.py  DTO       │  long-   │   ├── persistence.cpp        │
│   ├── models/      données   │  poll    │   ├── service.cpp            │
│   └── cli.py       opérateur │          │   └── json.cpp               │
└──────────────────────────────┘          └──────────────────────────────┘
```

Le contrôleur expose trois routes, dupliquées sous un chemin « api de mise à
jour » pour la discrétion réseau :

| Rôle | Route courte | Route exposée à l'implant |
|---|---|---|
| Enregistrement | `POST /register` | `POST /api/v2/updates/session` |
| Beacon | `POST /beacon` | `POST /api/v2/updates/check` |
| Résultat | `POST /result` | `POST /api/v2/updates/report` |

### Modèle de communication

Le canal est un **long-poll** : l'implant garde une requête `POST /check`
ouverte ; le contrôleur la retient de **20 à 35 secondes** (tirage aléatoire) et
répond dès qu'une commande est disponible. L'implant ne dort donc jamais entre
deux cycles : c'est le serveur qui impose le rythme (~2,4 requêtes/minute).

Les sections détaillées sont dans :

- `doc/architecture/ADR-001-poc-websocket.md` — POC initial (rejeté)
- `doc/architecture/ADR-002-HTTPS.md` — choix HTTPS vs WebSocket
- `doc/architecture/schema.md` — schéma des échanges
- `s0p0wn3d/README.md` — architecture du contrôleur

---

## Fonctionnalités

### Contrôleur

- Enregistrement d'agents avec `client_id` + `shared_key` provisionnés
- Session par jeton (`X-Session-Token`), TTL d'une heure, comparaison en temps constant
- File de commandes **par agent** (un agent ne consomme pas les commandes d'un autre)
- Long-poll avec gigue (20-35 s), serveur multi-threadé
- Résultats stockés par `command_id`, acquittement explicite
- CLI opérateur : lister les agents, générer un agent, envoyer une commande

### Implant

- Enregistrement automatique, re-enregistrement sur expiration de session (401)
- Exécution de commandes (système de fichiers, identité, réseau)
- Beacon avec **padding aléatoire** (la taille des requêtes n'est pas une signature)
- Backoff exponentiel avec gigue en cas d'échec réseau (30 / 60 / 120 / 300 s)
- Garde anti-boucle : si le contrôleur ne tient pas la requête, mode dégradé à 3 s
- **Persistance à deux niveaux** selon le contexte :
  - élevé → copie dans `%ProgramData%\Microsoft\WindowsUpdate\` + service `AUTO_START`
  - non élevé → copie dans `%LOCALAPPDATA%\…` + clé `HKCU\…\Run`
- Résilience : actions de récupération du SCM (5 relances à 5 s, compteur remis à zéro après 1 h)
- Instance unique par session (mutex local)
- Métadonnées de version plausibles, sous-système GUI en Release (aucune console)
- Nettoyage : suppression du service, des copies, de la clé et du binaire de lancement

---

## Prérequis

### Contrôleur

| Élément | Version |
|---|---|
| Python | 3.11 ou supérieur |
| Dépendances | `s0p0wn3d/requirements.txt` (Flask 3.0.3, questionary 2.1.0, requests 2.32.3…) |

### Implant

| Élément | Version |
|---|---|
| Windows | 10 / 11 x64 |
| Visual Studio | 2022 ou 2026 (outils C++) |
| CMake | **3.15 minimum** (politique `CMP0091`) |
| Runtime C++ | statique (`/MT`) — aucune DLL redistribuable requise sur la cible |

---

## Installation

### 1. Contrôleur

```powershell
cd s0p0wn3d
pip install -r requirements.txt
cd c2
python main.py
```

Le serveur écoute sur `0.0.0.0:8080`. Au premier lancement, autoriser Python dans
le pare-feu Windows (profil privé au minimum).

### 2. Agent à provisionner

Dans la CLI du contrôleur : **« Générer un agent »** → saisir `agent-01` et
`lab-2026` (ou les valeurs de votre `config.h`). Sans cette étape, `/register`
répond 401.

### 3. Implant

```powershell
cd s0p0wn3d\implant
cmake -S . -B out\build\x64-release -G "Visual Studio 18 2026" -A x64
cmake --build out\build\x64-release --config Release
```

Le binaire est produit dans `out\build\x64-release\sopown3d_implant.exe`.

Sur la VM :

```powershell
# installation (une seule fois)
.\sopown3d_implant.exe --install

# ou, sans argument : installe puis démarre selon le contexte
.\sopown3d_implant.exe
```

---

## Configuration

Tout est dans `s0p0wn3d/implant/include/config.h` :

| Constante | Rôle | Défaut |
|---|---|---|
| `C2_HOST` | adresse du contrôleur (surchargeable à la compilation par `/DC2_HOST=`) | `192.168.56.1` |
| `C2_PORT` | port du contrôleur | `8080` |
| `AGENT_ID` | identifiant provisionné côté contrôleur | `agent-01` |
| `AGENT_SHARED_KEY` | clé partagée provisionnée | `lab-2026` |
| `RegisterPath` / `BeaconPath` / `ResultPath` | routes du contrat | `/api/v2/updates/*` |
| `BeaconIntervalMs` | pause volontaire entre beacons (`0` = long-poll) | `0` |
| `BackoffMs` | paliers de reconnexion | 30/60/120/300 s |
| `PadMinBytes` / `PadMaxBytes` | padding aléatoire du corps | 256-1024 |

Côté contrôleur, la tenue du long-poll se règle dans
`s0p0wn3d/c2/controller/network.py` (`HOLD_MIN_SECONDS`, `HOLD_MAX_SECONDS`).

---

## Utilisation

### CLI opérateur

```
[*] Serveur C2 démarré sur http://0.0.0.0:8080
? Select an option:
  » Afficher les informations réseau
    Lister les agents
    Générer un agent
    Envoyer une commande
    Quitter
```

- **Générer un agent** : crée la paire `client_id` / `shared_key` côté serveur.
- **Lister les agents** : identifiant, état, dernière activité.
- **Envoyer une commande** : mise en file ; elle part au prochain beacon.

### Cycle typique

```
implant                          contrôleur
   │  POST /session (register)      │
   │────────────────────────────────►│  crée la session, renvoie un jeton
   │  POST /check  ── tenue 20-35s ─►│
   │◄────────────────────────────────│  commande (ou vide)
   │  exécution locale               │
   │  POST /report                   │
   │────────────────────────────────►│  acquitte, stocke le résultat
   │  POST /check …                  │
```

---

## Commandes de l'implant

| Commande | Effet |
|---|---|
| `pwd` | répertoire courant |
| `cd <chemin>` | change de répertoire |
| `dir [chemin] [offset]` (alias `ls`) | liste paginée, 1000 entrées par page, avec la commande de reprise |
| `cat <fichier>` (alias `type`) | affiche un fichier (binaire détecté → aperçu hexadécimal) |
| `mkdir <chemin>` | crée un répertoire |
| `rmdir <chemin>` | supprime un répertoire vide |
| `whoami` | utilisateur, groupe admin, élévation, intégrité |
| `hostname` | nom de la machine |
| `ipconfig` | adresses IPv4 par adaptateur |
| `ps` | processus en cours (PID, PPID, image), triés par PID |
| `exec <commande>` | lance une commande arbitraire via `cmd.exe` |
| `uninstall` | arrête et supprime la persistance, programme sa propre suppression |

### Deux moteurs

Les commandes natives répondent en interne, sans créer de processus, et sont
préfixées par `[natif]` dans le résultat. `exec` est le seul handler qui crée un
processus : il lance `%ComSpec% /d /s /c`, fusionne stdout et stderr, borne la
sortie à 64 Ko, tue le processus après 30 s et renvoie `[exit N]`.

Il n'y a **pas de repli automatique** : une commande inconnue renvoie une erreur
et ne crée rien. L'opérateur décide explicitement quand créer un processus.

| Cas | Chemin | Processus |
|---|---|---|
| `dir C:\Windows` | handler natif | aucun |
| `exec dir C:\Windows` | `cmd.exe` | 1 |
| `exec net user` | `cmd.exe` + `net.exe` | 2 |
| `bidule` | erreur | aucun |

Les résultats vides sont remplacés par `(pas de sortie)` : le contrôleur rejette
une valeur vide.

---

## Laboratoire

Configuration utilisée pour les tests (voir `#175` pour le manifest complet) :

| Élément | Valeur |
|---|---|
| Hôte | Windows 11, VirtualBox |
| Réseau VM | host-only `192.168.56.0/24`, hôte `192.168.56.1` |
| VM | Windows 11 (`vboxuser`), Defender actif, signatures à jour |
| Contrôleur | Python 3.13, Flask 3.0.3 |
| Compilateur | MSVC 19.51 (Visual Studio 18) |
| Liaison | statique (`/MT`), aucune dépendance redistribuable |

Le contrôleur tourne sur l'hôte, l'implant dans la VM. Le port 8080 doit être
autorisé en entrée sur l'hôte.

---

## MITRE ATT&CK

| Technique | ID | Implémentation |
|---|---|---|
| Windows Service | T1543.003 | service `AUTO_START` en `LocalSystem` |
| Registry Run Keys | T1547.001 | `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` |
| Masquerading | T1036 | nom `UpdateAssistant.exe`, métadonnées de version imitées |
| Web Protocols (HTTP) | T1071.001 | long-poll HTTP/JSON vers le contrôleur |
| Non-Standard Port | T1571 | port 8080 |
| Command and Scripting Interpreter | T1059 | exécution de commandes locales |
| Indicator Removal | T1070 | suppression du service, des copies et du binaire de lancement |
| Data Obfuscation | T1001 | padding aléatoire du corps des requêtes |

*Non implémenté à ce jour : T1555 (credentials), T1573 (canal chiffré).*

---

## Blue Team

### Artefacts produits

| Artefact | Où | Détection |
|---|---|---|
| Service `WindowsUpdateAssistant` | `HKLM\SYSTEM\CurrentControlSet\Services\…` | `sc query`, Autoruns, `Get-Service` |
| Chemin du binaire du service | valeur `ImagePath` | Autoruns, `Get-CimInstance Win32_Service` |
| Clé `Run` « Windows Update » | `HKCU\…\CurrentVersion\Run` | Autoruns, `reg query` |
| Copie `UpdateAssistant.exe` | `%ProgramData%` et/ou `%LOCALAPPDATA%` | scan, explorateur |
| Trafic périodique | TCP/8080 vers l'hôte | netflow, `netstat`, pare-feu |
| Suppression planifiée | `PendingFileRenameOperations` | `Get-ItemProperty`, Autoruns |
| Redémarrages de service | Journal Système, événements 7034/7036 | Event Viewer, corrélation de 7034 rapprochés |

Un arrêt demandé (`sc stop`, arrêt de Windows, `uninstall`) produit un 7036
banal : le service rapporte son état. Un arrêt brutal (`taskkill /F`, EDR,
gestionnaire de tâches) produit un 7034, que le service ne peut pas empêcher.
Un crash est converti en arrêt propre par le filtre d'exceptions terminal,
mais les relances rapprochées du SCM restent un motif visible.

### Remédiation

```powershell
sc.exe stop WindowsUpdateAssistant
sc.exe delete WindowsUpdateAssistant
Remove-Item -Recurse -Force C:\ProgramData\Microsoft\WindowsUpdate
Remove-Item -Recurse -Force "$env:LOCALAPPDATA\Microsoft\WindowsUpdate"
reg delete "HKCU\Software\Microsoft\Windows\CurrentVersion\Run" /v "Windows Update" /f
```

### Détection antivirus observée

Sur le poste de développement, Defender a déclenché
`Behavior:Win32/Persistence.A!ml` (corrélation dépôt d'exécutable + écriture de
clé `Run`). Sur la VM de test avec Defender à jour, la version actuelle n'a
**pas** été détectée lors du scan ciblé.

---

## Limitations

- **Pas de chiffrement** : le canal est en HTTP clair (ticket `#179`). Le contenu
  est lisible dans Wireshark ; seul le padding masque la taille.
- **Session 0** : le service tourne sans bureau → ni capture d'écran, ni keylog.
  Ces capacités exigent l'agent utilisateur (`HKCU\Run`).
- **Persistance utilisateur = au logon** : sans privilèges administrateur, aucun
  mécanisme documenté ne s'exécute avant l'ouverture de session.
- **Une seule session par agent** : un second `/register` invalide le jeton du
  premier.
- **Extraction de credentials non implémentée** (`#186`).
- **Pas de signature de code** : `NotSigned`, donc aucun crédit de confiance.

---

## Faiblesses connues

- Le chemin de la copie (`Microsoft\WindowsUpdate\UpdateAssistant.exe`) reste
  visible et cohérent avec un composant légitime, mais un analyste qui compare
  avec `System32` voit l'anomalie.
- Les métadonnées imitent Microsoft Corporation sans signature : incohérence
  immédiatement visible (`Get-AuthenticodeSignature` → `NotSigned`).
- Le nom du mutex (`Local\WindowsUpdateAssistant`) est énumérable.
- Pas de nettoyage des journaux d'événements (`#197` partiellement traité).
- Le quota de relances du SCM est de 5 par heure : au-delà, le service reste
  arrêté jusqu'à la fin de la période de réinitialisation.

---

## Sources

- [MITRE ATT&CK](https://attack.mitre.org/) — techniques et sous-techniques citées
- [Microsoft Learn — Services](https://learn.microsoft.com/windows/win32/services/services)
- [Microsoft Learn — Registry Run keys](https://learn.microsoft.com/windows/win32/setupapi/run-and-runonce-registry-keys)
- [Microsoft Learn — Authenticode](https://learn.microsoft.com/windows/win32/seccrypto/authenticode)
- Sujet du module `Sujet/Sujet/virology-project.pdf`
- ADR internes : `doc/architecture/ADR-001-poc-websocket.md`, `ADR-002-HTTPS.md`

---

## Auteurs

Projet réalisé en binôme dans le cadre du module **T-SEC-901 Virology**
(Epitech). Voir l'historique Git pour la répartition des contributions.
