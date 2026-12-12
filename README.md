# RetroPrompt 1.0

A Windows 98 SE chat client for a Windows 11 x64 relay on your home network. The relay uses Codex CLI with your ChatGPT account. Conversations and images live on the relay. Drafts stay on Windows 98. Prompts and attachments are sent to the online service for processing.

## Quick start

1. Download **RetroPrompt_1.0_Win11_Public.zip** from Releases. It includes the Windows 98 client. Compare its SHA-256 with SHA256SUMS.txt before extracting. The launcher is unsigned.
2. Run TEST_RELAIS.cmd, then RetroPrompt_Launcher.exe. Use Guided setup to install Codex CLI separately if needed, sign in, select your private LAN address and click **Start relay**.
3. Click **Test configuration**, then **Prepare Windows 98 folder**. Copy the entire RGT98 folder to the retro PC and run RetroPrompt.exe. Keep the relay awake. Never share the configured folder or access code.

[Installation, troubleshooting and migration](docs/INSTALLATION.md) · [Build instructions (French)](BUILD.md)

## Français

RetroPrompt permet de discuter depuis Windows 98 SE via un relais Windows 11 x64 sur le réseau domestique. Les conversations et images sont conservées sur le relais, les brouillons sur Windows 98. Les requêtes et pièces jointes sont envoyées au service en ligne pour traitement.

1. Dans Releases, télécharger **RetroPrompt_1.0_Win11_Public.zip**, qui inclut le client Windows 98. Comparer son empreinte SHA-256 avec SHA256SUMS.txt avant extraction. Le lanceur est non signé.
2. Exécuter TEST_RELAIS.cmd puis RetroPrompt_Launcher.exe. Choisir Français et suivre l’assistant pour installer Codex CLI séparément si nécessaire, se connecter, sélectionner l’adresse du réseau privé et **démarrer le relais**.
3. Tester la configuration, puis préparer le dossier Windows 98. Copier tout le dossier RGT98 sur le PC rétro et lancer RetroPrompt.exe. Garder le relais éveillé. Ne jamais publier le dossier configuré ni le code d’accès.

[Installation, dépannage et migration](docs/INSTALLATION.md) · [Compilation](BUILD.md)

## License / Licence

Original code © JohnSparthan · [GPL-3.0-only](LICENSE). Third-party components retain their own licenses. Les composants tiers conservent leurs licences respectives.

[Notices](licenses/) · [Dependencies / Dépendances](packaging/THIRD_PARTY.txt) · [MSYS2 sources](packaging/upstream-sources.json)

Independent project / Projet indépendant. Windows 10 untested / Windows 10 non testé.

### Source downloads / Téléchargement des sources

- `RetroPrompt_1.0_Sources.zip` contains both applications, BearSSL and the build scripts. Cette archive contient les deux applications en code source, BearSSL et les scripts de compilation.
- `mingw-w64-gcc-16.2.0-7.src.tar.zst` contains the GCC sources, patches and MSYS2 recipe for the two GCC runtime DLLs in the Windows 11 ZIP. Sources, correctifs et recette MSYS2 des deux DLL GCC du paquet Windows 11.
- Both files are available alongside the Windows downloads in this release. Neither is needed to run RetroPrompt. Ces deux fichiers accompagnent les téléchargements Windows. Leur installation est facultative.
