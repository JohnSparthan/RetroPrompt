# RetroPrompt 1.0 · JohnSparthan

## English

1. On Windows 11 x64, extract the complete Win11 archive to a writable folder and run RetroPrompt_Launcher.exe. Keep each installation in its own folder. The client for Windows 98 is included. TEST_RELAIS.cmd runs the offline self-test.
2. Open **Guided setup / Windows 98 folder**. Install Codex CLI from the linked official instructions if necessary, then choose **Sign in** and select your ChatGPT account in the browser. After installing Codex, reopen the launcher. **Test configuration** checks sign-in and the local TLS connection without sending a prompt.
3. Select the Windows 11 IPv4 address on the same LAN as the retro PC. On a trusted home network, open Settings → Network & internet → Wi-Fi or Ethernet → connected network properties and select Private. Allow runtime/bin/RetroPrompt_Relay.exe through Windows Firewall on the Private profile. The assistant shows the executable path. Connect both computers to the same home LAN, avoiding guest isolation.
4. **Click Start relay**. Keep the Windows 11 computer awake and connected to the Internet. On Windows 98 SE, install the Ethernet driver and TCP/IP, plug the cable into the router or switch, and use automatic IP assignment if available. Start → Run → winipcfg shows the adapter address. The address needed in RetroPrompt belongs to Windows 11.
5. Choose whether to include the access code (stored in readable form). **Prepare Windows 98 folder** creates RGT98 under the chosen destination. Transfer it using a trusted USB drive. Start RetroPrompt.exe on Windows 98 SE with RICHED20.DLL available and the clock set correctly. If you omitted the code, enter the launcher's code under Settings → Connection. Check the model list. Sending a message uses the connected account's quota. In RC1 testing one free account generated a reply with GPT-6-Luna. The catalogue and limits depend on the account.
6. Keep your existing client folder when testing. To merge settings into an export, copy the existing client folder to the transfer medium as RGT98 before preparing it. Updating that folder replaces its connection settings after confirmation and preserves drafts and UI preferences. A fresh export has fresh preferences. Use RELAY.TXT to identify the computer and address.

On first launch, Windows may display “Windows protected your PC” and “Unknown publisher” for RetroPrompt_Launcher.exe. This build is unsigned. Before opening it, check the downloaded ZIP with PowerShell (replace the filename) and compare the entire result with its entry in SHA256SUMS.txt from the release. Stop if they differ.

`Get-FileHash -Algorithm SHA256 ".\RetroPrompt_1.0_Win11_Public.zip"`

A fresh relay uses English for replies. Under Preferences → Languages you can choose the interface language and the default reply language separately. In File, **Export conversation** saves the text and **Export conversation with images** creates a ZIP.

### Recovery and migration

- A timeout calls for checking the relay address, Private network profile, firewall permission and relay status. A TLS refusal calls for checking the client clock and exporting from the intended relay. If authentication fails, enter the current access code. If a quota is exhausted, check the reset time.
- Renew the certificate only when replacing the identity. Stop the relay, renew, export again for each client, then start the relay. Ordinary exports reuse the current identity. The private key stays in donnees/identity on Windows 11.
- To migrate, close the old client, stop the old relay and back it up from its launcher. Stop the destination relay and restore that ZIP. The launcher reopens. Verify the address and **start the relay**. Export a client folder for the destination identity. Retain the old installation and archive. Preserve retroprompt.ini, drafts and files referenced by drafts. A conversation backup excludes private keys.
- Use Test configuration and Copy diagnostic to report a problem. Relay readiness on this computer and authenticated connections from other devices are reported separately.

## Français

1. Sur Windows 11 x64, extraire toute l’archive Win11 dans un nouveau dossier accessible en écriture. Ouvrir RetroPrompt_Launcher.exe. Le client Win98 est inclus. TEST_RELAIS.cmd permet le test hors ligne.
2. Choisir Français dans **Language**, puis **Configurer Win98**. Installer Codex CLI via le lien officiel, rouvrir le lanceur et choisir **Se connecter**. Sélectionner le compte ChatGPT voulu dans le navigateur. **Tester la configuration** vérifie le compte et la liaison TLS locale sans envoyer de message.
3. Choisir l’IPv4 du PC Windows 11 relié au réseau domestique. Sur ce réseau de confiance, ouvrir Paramètres → Réseau et Internet → Wi-Fi ou Ethernet → propriétés du réseau connecté → Privé. Dans le pare-feu, autoriser runtime/bin/RetroPrompt_Relay.exe sur le profil Privé. L’assistant indique son chemin exact. Éviter le Wi-Fi invité qui isole les appareils.
4. **Cliquer sur Démarrer le relais.** Garder Windows 11 éveillé et connecté à Internet. Sur Win98 SE, installer le pilote Ethernet et TCP/IP, brancher le câble à la box ou au switch et laisser la box attribuer une adresse. Démarrer → Exécuter → winipcfg permet de la vérifier. L’adresse à saisir dans RetroPrompt est celle de Windows 11.
5. Choisir si le code d’accès doit figurer en clair dans le dossier. **Préparer le dossier Windows 98** crée RGT98 à l’emplacement choisi. Transférer ce dossier complet par clé USB de confiance. Vérifier la date de Win98 et la présence de RICHED20.DLL, puis ouvrir RetroPrompt.exe. Si le code a été omis, saisir celui du lanceur dans Paramètres → Connexion. Vérifier la liste des modèles. Un message utilise le quota du compte. Un compte gratuit a répondu avec GPT-6-Luna lors des essais RC1. Les modèles et limites dépendent du compte.
6. Pour conserver ses réglages, copier son dossier client existant sur le support sous le nom RGT98 avant l’export. La mise à jour conserve les préférences et brouillons et demande confirmation pour remplacer la connexion. Un dossier neuf démarre avec les préférences par défaut. RELAY.TXT identifie le relais.

Au premier lancement, Windows peut afficher « Windows a protégé votre ordinateur » et « Éditeur inconnu » pour RetroPrompt_Launcher.exe. Cette compilation est non signée. Avant de l’ouvrir, vérifier le ZIP téléchargé avec PowerShell (adapter le nom du fichier) et comparer toute l’empreinte à celle de la même archive dans SHA256SUMS.txt de la version. En cas de différence, interrompre l’installation.

`Get-FileHash -Algorithm SHA256 ".\RetroPrompt_1.0_Win11_Public.zip"`

Un relais neuf utilise l’anglais pour les réponses. Dans Préférences → Langues, la langue de l’interface et celle des réponses se règlent séparément. Dans Fichier, **Exporter la conversation** enregistre le texte et **Exporter la conversation avec les images** crée un ZIP.

### Dépannage et migration

- **Délai dépassé** : vérifier adresse, relais actif, profil privé et pare-feu. **Erreur TLS** : vérifier la date et préparer le dossier depuis le bon relais. **Code refusé** : saisir le code actuel. **Quota épuisé** : consulter la date de renouvellement.
- Un export ordinaire réutilise le certificat. Pour renouveler l’identité, arrêter le relais, renouveler le certificat, actualiser les dossiers de tous les clients puis redémarrer le relais. La clé privée reste dans donnees/identity.
- Fermer l’ancien client, arrêter l’ancien relais puis sauvegarder son ZIP. Arrêter le relais de destination, restaurer le ZIP et attendre la réouverture du lanceur. Vérifier l’adresse, puis **démarrer le relais**. Préparer le dossier client depuis ce relais. Conserver l’ancienne installation, le ZIP, retroprompt.ini, drafts et les images référencées. La sauvegarde des conversations exclut les clés privées.
- Utiliser **Tester la configuration** puis **Copier le diagnostic** pour partager le résultat. Le test distingue le relais prêt en local de la connexion authentifiée d’un autre appareil.

Tested relay host / Système testé pour le relais : Windows 11 x64. Windows 10 x64 has yet to be tested / Le test Windows 10 x64 est prévu après publication.

## Sources and credits / Sources et crédits

RetroPrompt 1.0 © 2026 JohnSparthan · GPL-3.0-only · No warranty / Sans garantie.

Download RetroPrompt_1.0_Sources.zip and mingw-w64-gcc-16.2.0-7.src.tar.zst from this release for the project and GCC runtime sources. Les sources du projet et celles des bibliothèques GCC sont disponibles dans ces deux archives de la même version. See / voir licenses/THIRD_PARTY.txt and licenses/upstream-sources.json.

This software is based in part on the work of the Independent JPEG Group.
