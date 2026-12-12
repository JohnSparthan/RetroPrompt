# Reconstruction sous Linux

Utiliser Python 3.12+, GNU tar avec zstd, curl, objdump et les compilateurs Debian trixie i686-w64-mingw32-gcc et x86_64-w64-mingw32-gcc (GCC 14.2.0-19+27+b1, variante win32, MinGW-w64 12.0.0-5, binutils-mingw-w64 2.44-3+12+b1). Les deux compilateurs, ar et windres doivent être dans PATH. Choisir un cache neuf.

```sh
python3 client/build.py
python3 packaging/fetch.py cache
python3 packaging/pillow_core.py cache/pillow-12.3.0 cache/parts cache/_imaging.pyd
python3 assemble.py cache RetroPrompt_1.0_Win11_Public.zip
```

Le client et sa copie exportée proviennent de client/build-mingw/RetroPrompt.exe. BearSSL 0.6 provient des sources adaptées livrées dans client/vendor. Le point d’entrée ANSI est fourni par client/startup.c. Le compilateur cible i486 sans SSE. La carte d’édition de liens est produite dans client/build-mingw/client.map. La compilation du module Pillow cible UCRT x64 et conserve le module principal avec libjpeg et zlib. Le certificat, les brouillons, les conversations et les identifiants sont propres à chaque utilisateur.


## Composants tiers

Les notices sont dans licenses/, les dossiers dist-info du runtime et les paquets amont. L’inventaire des archives MSYS2 épinglées figure dans packaging/packages.json. Les entrées représentent le cache de construction, dont seule une partie sert au produit. Pour XZ seul liblzma (0BSD) est requis. Pour zstd on retient BSD-3-Clause et pour la crate self_cell l’option Apache-2.0. Les DLL de Windows sont fournies par le système. Les deux DLL VC Runtime de l’ancienne distribution ne sont plus livrées. Le relais est une copie de l’hôte Python MSYS2 renommée sans modification des octets. L’icône du projet est dans le lanceur et le client.

Pour l’essai sur matériel réel, vérifier le client exporté avec le certificat du même relais, la connexion TLS, la liste des modèles et l’affichage d’une réponse. Vérifier également l’accès aux archives, la fermeture puis la réouverture des deux applications. La compatibilité Windows 10 n’a pas été testée.

## Reproduction du paquet public

Pour le client seul, placer client/build-mingw/RetroPrompt.exe, LICENSE renommé COPYING.TXT, licenses/MINGW.TXT, licenses/BearSSL.txt, docs/README_EN.txt et docs/README_FR.txt à la racine du ZIP Win98.

Les chemins de compilation influencent les diagnostics intégrés à Pillow, la base de chargement et l’ordre des imports. Pour la comparaison binaire du 12 décembre 2026, le cache absolu du module était `/workspace/scratch/c44f2f5918cd/.build/ucrt` et les outils MinGW se trouvaient sous /tmp, avant le cache dans l’ordre lexicographique. Les dates et la compression du ZIP peuvent différer.

Les sources MSYS2 de GCC sont jointes à la version publiée pour les bibliothèques libgcc et libstdc++. Décompresser le fichier .src.tar.zst et consulter mingw-w64-gcc/PKGBUILD pour les options UCRT64, les dépendances et les correctifs. La construction normale de RetroPrompt réutilise les paquets MSYS2 binaires vérifiés par packaging/fetch.py.

## GitHub Actions (unsigned builds)

The `Build and test unsigned packages` workflow (`.github/workflows/build.yml`)
rebuilds the client, the Pillow core and the Windows 11 launcher on GitHub-hosted
runners. It runs on pushes to `main`, pull requests and manual dispatches. The
Debian cross-compiler/header/binutils versions and third-party archive hashes
are pinned; action revisions are pinned to commit SHAs. The Debian base image
and host runner receive updates, so this is not a promise of bit-identical ZIPs.
A build fails rather than silently accepting a different pinned package.

The workflow produces the public Win11 ZIP, the standalone Win98 ZIP, a source
ZIP, `SHA256SUMS.txt` and `BUILD_PROVENANCE.json` (commit, run, tool versions,
installed Debian packages and hashes of the packaged files). A second job on
Windows Server 2022 verifies the downloaded hashes and runs the packaged
Tk/image and relay self-tests offline. It needs no Codex account or API key.
This automated test complements, but does not replace, real Win98/Win11 tests.

Open **Actions → Build and test unsigned packages → Run workflow** to start a
build manually. The run must show **both jobs successful** before using its
artifact. Artifacts expire after 30 days; they are test outputs, not new GitHub
Releases. The workflow has read-only repository permissions and never updates
an existing release or tag.

### SignPath preparation

These artifacts establish GitHub Actions build provenance. They remain
**unsigned**. No SignPath token or signing job is configured yet. Once the
Foundation accepts the application, configure the approved project and artifact
policy, obtain the maintainer's approval for the GitHub App permissions, and add
the signing integration after successful tests. Only RetroPrompt's own client
and launcher are signing candidates; bundled third-party executables are not
silently treated as our own code. Re-check Win98 compatibility after signing.
See https://docs.signpath.io/trusted-build-systems/github .
