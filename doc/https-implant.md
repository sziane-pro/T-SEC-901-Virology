# Canal HTTPS implant / contrôleur

Cible : [#179](https://github.com/sziane-pro/T-SEC-901-Virology/issues/179) (chiffrement des communications),
préparation de [#180](https://github.com/sziane-pro/T-SEC-901-Virology/issues/180) (preuve Wireshark).

## Principe

TLS est terminé des deux côtés :

- **contrôleur** : `ssl_context` passé à `app.run()` dans `c2/controller/main.py` ;
- **implant** : `WINHTTP_FLAG_SECURE` posé sur chaque `WinHttpOpenRequest` dans
  `implant/src/network.cpp`, piloté par la constante `USE_TLS` de `implant/include/config.h`.

Aucun chiffrement applicatif n'est ajouté par-dessus : TLS fournit la confidentialité,
l'intégrité et l'authentification du serveur (asymétrique dans la poignée de main,
symétrique pour les données).

## Certificats

`cert.pem` et `key.pem` vivent dans `s0p0wn3d/c2/config/`. **Ils ne sont pas versionnés**
(`c2/config/*.pem` est dans `.gitignore`) et **la clé privée ne doit jamais être commitée**.
Le contrôleur démarre en HTTP clair avec un avertissement si les fichiers sont absents,
pour qu'un clone du dépôt reste utilisable.

### Cas A : certificat d'une autorité publique

Le nom doit être dans le SAN du certificat. `C2_HOST` doit donc être ce nom, jamais l'IP :

```cpp
#define C2_HOST L"mon-domaine.example"
```

La cible doit résoudre ce nom. En lab isolé, une entrée `hosts` sur la VM suffit :

```
192.168.56.1   mon-domaine.example
```

### Cas B : certificat auto-signé (lab sans dépendance externe)

Le certificat doit contenir l'IP dans son SAN, sinon la validation du nom échoue :

```powershell
& "C:\Program Files\Git\usr\bin\openssl.exe" req -x509 -newkey rsa:2048 -nodes `
  -keyout key.pem -out cert.pem -days 365 -subj "/CN=192.168.56.1" `
  -addext "subjectAltName=IP:192.168.56.1"
```

Puis, une seule fois, sur la cible :

```powershell
Import-Certificate -FilePath cert.pem -CertStoreLocation Cert:\LocalMachine\Root
```

Avec ce cas, `C2_HOST` reste `192.168.56.1` et `USE_TLS` vaut 1.

## Vérifications

Dans cet ordre, et s'arrêter au premier échec :

```powershell
# 1. le port répond (depuis la cible)
Test-NetConnection 192.168.56.1 -Port 8080

# 2. TLS est bien terminé par le contrôleur (erreur HTTP attendue, pas TLS)
Invoke-WebRequest "https://<nom>:8080/api/v2/updates/check" -Method POST

# 3. le certificat présenté est le bon
$tcp = New-Object Net.Sockets.TcpClient("<nom>", 8080)
$ssl = New-Object Net.Security.SslStream($tcp.GetStream(), $false, {$true})
$ssl.AuthenticateAsClient("<nom>")
$ssl.RemoteCertificate.Subject
```

## Erreurs rencontrées

| Symptôme | Cause |
|---|---|
| `12175` (`ERROR_WINHTTP_SECURE_FAILURE`) côté implant | nom absent du SAN, ou racine non approuvée sur la cible |
| `400 Bad request version ('\x16\x03\x01...')` dans les logs Flask | client HTTPS sur un serveur HTTP : `ssl_context` absent ou non chargé |
| `[!] Certificat absent dans c2/config` | `.pem` manquants : le contrôleur tourne en clair |
| connexion refusée depuis la cible | contrôleur non lancé, ou `netstat` montre `127.0.0.1:8080` au lieu de `0.0.0.0:8080` |

## Preuve du chiffrement (#180)

Deux compilations suffisent, grâce à `USE_TLS` :

```powershell
# A. référence en clair : USE_TLS 0
# B. canal chiffré   : USE_TLS 1
```

Capturer dans les deux cas le même échange de beacon. La capture A doit montrer les
en-têtes HTTP et le JSON (`client_id`, `pad`) en clair ; la capture B doit montrer
`ClientHello` puis des `Application Data` opaques. Les deux fichiers sont à joindre à #180.
