# Étude : la génération d'images NVIDIA dans Cervin

*Étude du 6 décembre 2026, faite sur la branche `main` (Cervin v1.2.1, Streamline v2.14.16). Aucune ligne de code n'a été changée. Rien n'a pu être compilé ni testé ici : tout ce qui touche au matériel est à vérifier sur le PC RTX.*

## Résumé

- **Est-ce possible ?** Oui. Cervin passe déjà par NVIDIA Streamline pour le DLSS, et Streamline sait faire la génération d'images NVIDIA (« DLSS Frame Generation », ou DLSS-G) sous Vulkan. Mais un émulateur ne se comporte pas comme un jeu PC, et plusieurs points devront être adaptés : le rythme d'affichage, le HUD, les menus et la caméra.
- **Meilleure option tout de suite (zéro code) :** essayer **NVIDIA Smooth Motion**, la génération d'images du pilote. Elle marche avec les applis Vulkan sur RTX 50 et RTX 40 et s'active pour `Cervin.exe` dans l'application NVIDIA. Il faut couper « Génération d'images : Cervin » pendant le test.
- **Meilleure option intégrée :** DLSS-G via Streamline, seulement dans les jeux qui appellent eux-mêmes le DLSS, comme Mario Kart World. Effort estimé : **gros**, de l'ordre de 2 à 3 semaines de sessions avec des tests réguliers du propriétaire. La génération ne marche que sur **RTX 40 / 50** (et le mode multi-images ×3 à ×6 seulement sur RTX 50). Les RTX 30 n'ont rien.
- **Piste pour toutes les cartes :** la génération d'images d'AMD FSR 3.1 sous Vulkan (licence MIT, fonctionne aussi sur RTX 30). L'effort est proche de celui de DLSS-G, mais la qualité est plus faible.

---

## 1. Petit lexique

| Mot | Sens simple |
|---|---|
| **Génération d'images** (frame generation, FG) | Le PC invente une image entre deux vraies images du jeu. 60 i/s semblent devenir 120. Le jeu ne tourne pas plus vite et ne réagit pas plus vite. |
| **Multi Frame Generation** (MFG) | Plusieurs images inventées entre deux vraies (×3, ×4, jusqu'à ×6). Réservé aux RTX 50. |
| **Streamline** (SL) | La boîte à outils de NVIDIA qui relie un programme au DLSS, au DLSS-G et à Reflex. Cervin charge `sl.interposer.dll` depuis le PC de l'utilisateur. |
| **Interposer** | La DLL de Streamline qui se glisse entre Cervin et Vulkan. Elle intercepte certains appels, comme « afficher l'image ». |
| **Vecteurs de mouvement** (motion vectors, MV) | Pour chaque pixel, de combien il a bougé depuis l'image précédente. |
| **Profondeur** (depth) | La distance de chaque pixel à la caméra. |
| **HUD / UI** | Ce qui est dessiné par-dessus la scène : chrono, position, objets, mini-carte, menus. |
| **Image sans HUD** (HUD-less colour) | La scène finale *avant* l'ajout du HUD. NVIDIA s'en sert pour ne pas déformer le HUD. |
| **Reflex / PCL** | Outil de NVIDIA qui réduit la latence (le délai entre l'appui sur un bouton et l'écran). PCL, ce sont des « marqueurs » placés dans chaque image (« début de la simulation », « début de l'affichage »…). **Obligatoire avec DLSS-G.** |
| **Swapchain / present** | La file d'images que Vulkan affiche à l'écran, et l'appel qui envoie une image à l'écran (`vkQueuePresentKHR`). |
| **Pacer / cadencement** | Le code qui décide *quand* afficher chaque image pour que le mouvement soit régulier. |
| **Flux optique** (optical flow) | Le calcul du mouvement de l'image entière. Avant DLSS 4, il était fait par une puce dédiée des RTX 40. Depuis DLSS 4, c'est un modèle d'IA. |

---

## 2. Ce que Cervin a déjà

### 2.1 Le DLSS via Streamline

- `src/video_core/vulkan_common/streamline.cpp` / `.h` :
  - cherche `sl.interposer.dll` (dossier utilisateur `streamline`, `EDEN_STREAMLINE_DIR`, ou à côté de l'exe) et vérifie la signature NVIDIA ;
  - démarre Streamline avec **une seule fonction**, `sl::kFeatureDLSS`, en **accrochage manuel** (`eUseManualHooking`) et en mode Vulkan ;
  - **refuse** les versions de DLSS qui demandent des files Vulkan en plus (`vkNumComputeQueuesRequired` / `vkNumGraphicsQueuesRequired` ≠ 0 → retour à FSR 3.1). C'est important, parce que DLSS-G en demande (voir §3.2) ;
  - `AttachDevice()` donne le device à Streamline (`slSetVulkanInfo`, avec la file graphique comme file de calcul) et **fait déjà passer par l'interposer** `vkCreateSwapchainKHR`, `vkDestroySwapchainKHR`, `vkGetSwapchainImagesKHR`, `vkAcquireNextImageKHR`, `vkQueuePresentKHR` et `vkDeviceWaitIdle`. C'est déjà la moitié du branchement dont DLSS-G a besoin.
- `src/video_core/renderer_vulkan/vk_streamline_dlss.cpp` / `.h` (`StreamlineDlssUpscaler`) : remplace l'appel DLSS du jeu. Il reçoit la couleur, la profondeur (inversée), les vecteurs de mouvement, le décalage de jitter, la taille de rendu et la taille de sortie. Les **matrices de caméra sont mises à « identité »** (des valeurs neutres) parce que Cervin ne les connaît pas. Le DLSS de mise à l'échelle n'en a pas besoin.
- Appel : `TextureCacheRuntime::UpscaleWithFsr3()` → `UpscaleWithDlss()` dans `vk_texture_cache.cpp`, déclenché depuis `vk_rasterizer.cpp` (`AccelerateTemporalUpscale`) **quand le jeu appelle son DLSS**. Un saut de plus de 250 ms entre deux appels (menu, chargement, cinématique) remet l'historique à zéro (`reset`).
- Streamline est fixé en **v2.14.16** (`cpmfile.json`), et c'est la dernière version (16 oct. 2026). Le panneau `src/yuzu/configuration/nvidia_dlss_panel.cpp` télécharge le zip du SDK depuis GitHub et n'en sort que `sl.interposer.dll` et `nvngx_dlss.dll`. Les autres modules (`sl.dlss.dll`…) viennent des téléchargements de l'application NVIDIA (OTA).

### 2.2 La génération d'images « Cervin (tous jeux) » existe déjà

C'est un point essentiel pour la suite : `main` contient déjà sa propre génération d'images.

- `src/video_core/renderer_vulkan/vk_frame_gen.cpp` / `.h` (`FrameGen`) : estime le mouvement en comparant l'image précédente et la nouvelle (recherche par blocs sur des images réduites), puis dessine l'image du milieu. Elle ne reçoit **aucune donnée du jeu** (ni profondeur, ni vecteurs).
- Réglage `frame_generation` (`settings.h`), énumération `FrameGeneration { Off, Cervin }` (`settings_enums.h`, « les nouvelles valeurs vont à la fin »). Libellé : « Frame generation ».
- Branchée dans le fil d'affichage `PresentManager::PresentThread()` (`vk_present_manager.cpp`). Elle n'invente une image que si l'écran a un rafraîchissement libre avant la prochaine vraie image (la « deferred hold » du pacer). Elle ne fait rien quand le GPU est déjà en retard.

### 2.3 L'affichage et le cadencement

- `renderer_vulkan.cpp` : chaque image de la console (après la composition de l'écran, avec le HUD) est dessinée dans un `Frame` puis confiée à `PresentManager::Present()`.
- `vk_present_manager.cpp` : un fil « VulkanPresent » sort les images de la file, les **retient** jusqu'au bon rafraîchissement (`PaceFrame`, avec `VK_KHR_present_wait`), puis les copie dans la swapchain (`CopyToSwapchainImpl` : acquire → copie → present).
- `vk_swapchain.cpp` : format `B8G8R8A8_UNORM` (SDR) ; mode FIFO / Mailbox / Immediate selon le réglage VSync ; recréation quand la taille change.
- Côté console émulée : `src/core/hle/service/vi/conductor.cpp` envoie la VSync de la Switch (60 Hz). Le jeu avance au rythme de la console, **pas** au rythme de l'écran du PC.

### 2.4 FSR

- FSR 3.1 (mise à l'échelle seulement), compilé à partir des sources MIT d'AMD (`externals/FidelityFX-FSR`, `vk_fsr3_upscaler.*`). C'est la solution de repli du DLSS.
- FSR 4 via le runtime FidelityFX qu'AMD fait télécharger (`ffx_runtime.*`, `vk_fsr4_upscaler.*`). Les en-têtes `externals/ffx-api` ne contiennent que la partie **mise à l'échelle** (`ffx_upscale.h`), pas la génération d'images.

---

## 3. DLSS Frame Generation (`sl.dlss_g`) sous Vulkan

### 3.1 Versions

- Le guide DLSS-G de Streamline a des sections Vulkan depuis la première version publique (**v2.0.0, mars 2023**). Le flux optique natif Vulkan est arrivé en **v2.0.1 (avril 2023)**, avec le pilote 527.64 ou plus récent. La version exacte de la « première prise en charge officielle Vulkan » n'est écrite dans aucune note de version (*non vérifié*).
- **Dernière version : SL 2.14.16 (16 oct. 2026)**, celle que Cervin utilise déjà. La 2.14.1 (sept. 2026) a ajouté la prise en charge de Reflex sous Vulkan via `VK_NV_low_latency2`.
- Modes : `eOff`, `eOn`, `eAuto` (ancien), `eDynamic`. Jusqu'à **×6** (5 images inventées). Le **mode dynamique (MFG dynamique) est réservé à D3D12** : « The application is using Vulkan » figure dans la liste des raisons de refus.

### 3.2 Ce qu'il faut côté Vulkan

1. **Démarrer Streamline avec trois fonctions de plus** : `kFeatureDLSS_G`, `kFeatureReflex`, `kFeaturePCL`.
2. **Créer le device avec ce que DLSS-G demande.** Avec l'accrochage manuel (le choix de Cervin), il faut appeler `slGetFeatureRequirements(kFeatureDLSS_G)` *avant* de créer l'instance et le device, puis ajouter :
   - les extensions demandées ; l'interposer active au moins `VK_KHR_timeline_semaphore`, `VK_KHR_push_descriptor`, et les fonctions 1.2 timelineSemaphore, descriptorIndexing et bufferDeviceAddress ;
   - **des files Vulkan en plus** (graphique et/ou calcul), placées *après* celles de Cervin dans la même famille ;
   - pour le flux optique natif : `VK_NV_optical_flow` et une file de flux optique. Elle doit être **seule dans sa famille** et à l'indice 0. Sans elle, DLSS-G passe en mode « interop », plus lent. On ne sait pas si le modèle IA de DLSS 4 a encore besoin de cette file (*non vérifié*).
   - Ensuite `slSetVulkanInfo` avec ces indices (`sl::VulkanInfo` : `computeQueueIndex/Family`, `graphicsQueueIndex/Family`, `opticalFlowQueueIndex/Family`, `useNativeOpticalFlowMode`).
3. **Accroches obligatoires** : celles que Cervin a déjà, plus `vkCreateWin32SurfaceKHR` et `vkDestroySurfaceKHR`.
4. **Sémaphores** : Streamline attend le sémaphore du present et signale lui-même celui de l'acquire. Cervin doit attendre ce sémaphore avant de dessiner dans l'image de la swapchain (c'est déjà le cas).
5. **Contraintes** (guide DLSS-G, §1, §5, §11, §12, §17, §18, §22) :
   - Windows 10 20H1 ou plus récent, avec la **planification GPU accélérée par le matériel** (HAGS) activée ;
   - **une seule swapchain** ;
   - couper DLSS-G avant un changement de taille de fenêtre ou un passage plein écran / fenêtré ;
   - recréer la swapchain quand on allume ou éteint DLSS-G ;
   - **sous Vulkan, la VSync réglée par l'appli n'est pas prise en charge avec DLSS-G** (D3D12 seulement) : il faut compter sur G-SYNC/VRR ou sur la VSync forcée par le pilote ;
   - HDR uniquement en HDR10 (Cervin est en SDR 8 bits : pas de souci) ;
   - taille minimale de l'image (`minWidthOrHeight`).
6. **Coût** : environ 1,1 à 2,8 ms par image en ×2, et 1,8 à 5,3 ms en ×4. Mémoire vidéo : environ 270 Mo en 1080p et 725 Mo en 4K.

### 3.3 Les entrées

- **Obligatoires : la profondeur et les vecteurs de mouvement**, avec les mêmes règles que pour le DLSS de mise à l'échelle (Cervin les a déjà au moment de l'appel DLSS du jeu). L'image à afficher (back buffer) est prise automatiquement par Streamline.
- **Facultatives mais « critiques » pour la qualité** : l'**image sans HUD** et/ou un **masque du HUD** (`kBufferTypeUIAlpha`). Elles doivent avoir **exactement la taille de l'image affichée**.
- Les ressources sont étiquetées (« tag ») avec la durée de vie `eValidUntilPresent` : elles doivent **rester intactes jusqu'à l'affichage**. Sous Vulkan, Streamline ne garde pas de référence : c'est à Cervin de ne pas les réutiliser trop tôt.
- **Constantes** (`sl::Constants`, une fois par image) : matrices de caméra (`cameraViewToClip`, `clipToCameraView`, `clipToPrevClip`, `prevClipToClip`), jitter, `mvecScale`, position et axes de la caméra, near/far/FOV, `reset`… Des constantes invalides donnent l'erreur `eFailCommonConstantsInvalid`. La détection automatique des changements de scène se coupe si les axes ne sont pas orthonormés. **Ce que fait DLSS-G avec des matrices « identité » n'est pas documenté** : il faut s'attendre à une qualité moindre, sans plantage garanti (*à tester*).
- **Options** (`sl::DLSSGOptions`) : `mode`, `numFramesToGenerate`, `flags` (dont **`eRetainResourcesWhenOff`** pour éviter un à-coup au rallumage, et `eEnableFullscreenMenuDetection`), `queueParallelismMode`…
- **État** (`sl::DLSSGState`) : `status`, `numFramesActuallyPresented`, `numFramesToGenerateMax`, `minWidthOrHeight`, mémoire estimée. C'est utile pour la barre d'état de Cervin.
- **Images « invalides »** (chargement, pause, menus, cinématiques) : mettre les étiquettes à vide ou passer en `eOff`.

### 3.4 Reflex et PCL : obligatoires

- Une intégration Reflex hors de Streamline ne compte pas. Sans Reflex, l'état passe à `eFailReflexNotDetectedAtRuntime`.
- À chaque image :
  - `slGetNewFrameToken` ;
  - `slReflexSleep`, **même si Reflex est réglé sur « off »** ;
  - les marqueurs `slPCLSetMarker` : `eSimulationStart/End`, `eRenderSubmitStart/End`, `ePresentStart/End` (et `ePCLatencyPing`).
- `slReflexSetOptions` au moins une fois.
- **Le numéro d'image des marqueurs Present doit correspondre à celui des constantes.** Sinon le journal affiche « common constants cannot be found for frame N ».
- Le cadencement des images inventées est fait par **le pacer de Streamline**, qui affiche de façon asynchrone et peut sauter des images inventées. Pour limiter les i/s, NVIDIA conseille son propre limiteur (`frameLimitUs`).

### 3.5 Les cartes graphiques

| Carte | DLSS-G | Multi-images (×3 à ×6) |
|---|---|---|
| RTX 50 | oui | oui (fixe ; le dynamique est réservé à D3D12) |
| RTX 40 | oui (×2) | non |
| RTX 30 / 20 | **non** (seulement le DLSS de mise à l'échelle). Il existe des mods non officiels, à exclure. | non |

Pilote : Streamline demande au moins la 512.15, et le flux optique Vulkan la 527.64. La version minimale pour DLSS-G sous Vulkan n'a pas été trouvée (*à vérifier* : en pratique, un pilote récent de 2026).

---

## 4. Comment ça s'intègre dans Cervin : les vrais problèmes

### 4.1 Le jeu n'avance pas au rythme du PC

Un jeu PC fait : simulation → rendu → affichage, en boucle, et Reflex le fait attendre au bon moment. Dans Cervin, trois fils séparés interviennent :

1. le **processeur émulé** fait tourner le jeu au rythme de la VSync de la Switch ;
2. le **fil GPU** exécute les commandes du jeu : c'est là qu'a lieu l'appel DLSS, au milieu de l'image ;
3. le **fil d'affichage** montre l'image *plus tard*, après la composition de l'écran de la console (avec le HUD).

Conséquences :

- **Le jeton d'image (`FrameToken`) doit suivre l'image** de l'appel DLSS (fil GPU) jusqu'au `vkQueuePresentKHR` (fil d'affichage). Il faut l'ajouter dans la structure `Frame`.
- **La profondeur et les vecteurs doivent être copiés** dans des images appartenant à Cervin au moment de l'appel DLSS, parce que le jeu réutilise ses tampons pour l'image suivante avant que l'affichage ait lieu (`eValidUntilPresent`). Coût : deux petites copies par image, à la taille de rendu.
- **Où placer les marqueurs Reflex ?**
  - « simulation » = entre deux images envoyées par le jeu (file `nvnflinger`) ;
  - « submit » = les envois du fil GPU pour cette image ;
  - « present » = le fil d'affichage.
  
  Il ne faut **pas** laisser `slReflexSleep` endormir le processeur émulé : cela fausserait le temps de la console. Il faut l'appeler avec Reflex « off », ou sur le fil d'affichage, et vérifier que DLSS-G l'accepte (*à tester*). Le gain de latence de Reflex sera faible dans un émulateur. Ici, Reflex sert surtout à satisfaire DLSS-G.

### 4.2 Le cadencement : deux pacers ne peuvent pas cohabiter

- Le pacer de Cervin (`PaceFrame`, la « deferred hold » et `present_wait`) retient chaque image jusqu'à un rafraîchissement précis. Le pacer de Streamline fait la même chose pour les images inventées. **Quand DLSS-G est actif, il faut couper le pacer de Cervin** (comme quand `present_wait_enabled` vaut faux) et laisser Streamline décider.
- **La génération « Cervin (tous jeux) » doit être coupée** quand DLSS-G est actif : ce sont deux choix d'un même menu (voir §7).
- **VSync** : sous Vulkan, DLSS-G ne prend pas en charge la VSync de l'appli. Il faut sans doute forcer le mode Immediate ou Mailbox quand DLSS-G est allumé et compter sur **G-SYNC/VRR**, ou sur la VSync « forcée » du panneau NVIDIA. Sans écran VRR, il y a un risque de déchirure de l'image (*à tester*).
- Le jeu reste à 60 i/s (rythme de la Switch) : DLSS-G ×2 → 120 i/s affichées, ×4 → 240 (RTX 50). Si le PC n'arrive pas à tenir 60 réelles, DLSS-G multiplie une cadence irrégulière : le ressenti peut être pire.
- Cervin recrée la swapchain quand la taille change (`CopyToSwapchainImpl`). Il faudra couper DLSS-G **avant**, puis le rallumer.

### 4.3 Le HUD et les menus

- L'appel DLSS du jeu a lieu **avant** les effets de fin d'image du jeu (bloom, couleurs) et **avant** le HUD. La sortie du DLSS **n'est donc pas** une « image sans HUD » valable : les couleurs ne seraient pas les mêmes que celles de l'image finale. Cervin n'a pas non plus de masque du HUD.
- **Version 1 réaliste : sans image sans HUD ni masque.** DLSS-G devinera le HUD seul, avec des défauts possibles sur le chrono, la position, la mini-carte et l'objet tenu (bords qui « bavent »). On peut tester `eEnableFullscreenMenuDetection` pour les menus.
- Plus tard, on pourrait chercher à extraire un masque du HUD de Mario Kart World (repérer la passe qui dessine le HUD dans le rasterizer). C'est faisable en théorie, mais long et propre à chaque jeu.
- La profondeur et les vecteurs sont à la **taille de rendu** (comme pour le DLSS), alors que l'image affichée est à la taille de la fenêtre, avec d'éventuelles bandes noires. Il faudra indiquer à Streamline la zone utile (étiquette du back buffer avec un sous-rectangle) et vérifier l'alignement.

### 4.4 Les images sans appel DLSS

- Menus, chargements, cinématiques, certaines vues : le jeu n'appelle pas le DLSS, donc il n'y a ni profondeur ni vecteurs. Il faut alors passer DLSS-G en **`eOff` avec `eRetainResourcesWhenOff`**, ou mettre les étiquettes à vide. On peut réutiliser le seuil de 250 ms qui existe déjà pour le `reset`.
- Le passage marche/arrêt doit être lissé (par exemple attendre quelques images avec DLSS avant de rallumer), sinon on risque un à-coup à chaque entrée dans un menu.
- Écran partagé ou plusieurs appels DLSS dans la même image : DLSS-G ne prend **qu'un seul** jeu d'entrées par image. Version 1 : couper DLSS-G dès qu'il y a plus d'un appel dans l'image (*à vérifier sur Mario Kart World en multijoueur local*).

### 4.5 La caméra

Cervin ne connaît pas la caméra du jeu : les matrices restent « identité », et `cameraMotionIncluded = true` (les vecteurs du jeu contiennent déjà le mouvement de la caméra). Le `reset` vient de l'heuristique actuelle. Risques :
- la détection automatique des changements de scène est désactivée ou peu fiable : des images « mélangées » sont possibles lors des coupures de caméra (replays, départ de course) ;
- DLSS-G pourrait rejeter les constantes : c'est le premier point à tester.

---

## 5. Les autres solutions

### 5.1 NVIDIA Smooth Motion (dans le pilote)

- Génération d'images faite **par le pilote**, sans aide de l'appli (comme « Cervin (tous jeux) », mais avec le modèle IA de NVIDIA).
- **Vulkan pris en charge depuis le pilote 576.40 (mai 2025)** sur RTX 50 ; **RTX 40 depuis le pilote 581.08 et l'application NVIDIA (août 2025)**. Des émulateurs (RPCS3, Cemu) étaient cités comme bénéficiaires. Pas de RTX 30. *(Sources de presse, à revérifier dans les notes du pilote.)*
- **Activation** : application NVIDIA → Graphismes → Paramètres du programme (`Cervin.exe`) ou globaux → Smooth Motion. Possible aussi avec NVIDIA Profile Inspector.
- **Une appli ne peut pas l'allumer elle-même** : aucune API documentée n'a été trouvée (le réglage NVAPI/DRS n'est pas public). Cervin peut seulement l'expliquer dans ses réglages.
- Défauts : pas de profondeur ni de vecteurs du jeu, donc plus d'erreurs sur le HUD et les mouvements rapides. Les limiteurs d'i/s externes et la VSync forcée peuvent le gêner. Le pacer de Cervin et Smooth Motion devront être testés ensemble.

### 5.2 AMD FSR 3.1 Frame Generation (Vulkan, toutes marques)

- Disponible sous Vulkan depuis le **FidelityFX SDK 1.1.0 (juillet 2024)**. La génération est séparée de la mise à l'échelle et marche **avec n'importe quel upscaler, donc avec le DLSS de Cervin**. Licence **MIT** : le code peut être intégré.
- Fonctionnement : FSR **remplace la swapchain** (`ffxReplaceSwapchainForFrameinterpolationVK`, ou l'API FFX `CreateContextDescFrameGenerationSwapChainVK`) et donne ses propres fonctions `present` et `acquire`. Il demande des files Vulkan en plus (calcul asynchrone, affichage) et crée 2 fils.
- Entrées : profondeur, vecteurs, near/far/FOV, `reset`, un numéro d'image qui avance de 1 à chaque image. Pour le HUD, au choix : une fonction de rappel qui dessine le HUD (le mieux), une texture de HUD, ou une image sans HUD.
- **Marche sur toutes les cartes** : RTX 30, AMD, Intel.
- FSR 4 / « Redstone » (SDK 2.4, oct. 2026) : la génération par IA est **réservée aux RDNA 4**. Une génération « analytique » (sans IA) reste disponible pour les autres cartes.
- Les mêmes problèmes que DLSS-G se posent pour Cervin (HUD, pacer, ressources gardées jusqu'à l'affichage), mais **sans Reflex** et sans DLL externe à charger.

### 5.3 Lossless Scaling (externe)

Un outil payant sur Steam, qui marche avec toutes les cartes et que les joueurs utilisent avec les émulateurs. Rien à coder. Il est cité seulement pour comparaison.

### 5.4 Comparaison

| Solution | Effort pour Cervin | Qualité attendue | Latence ajoutée | Qui peut l'utiliser |
|---|---|---|---|---|
| Cervin (tous jeux), déjà là | aucun | correcte, défauts sur le HUD et les mouvements rapides | une demi-image environ | tout le monde (écran ≥ 2× la cadence du jeu) |
| **Smooth Motion** | **aucun** (doc seulement) | bonne, sans données du jeu | faible à moyenne (pas de Reflex) | RTX 40 / 50, pilote récent |
| **DLSS-G** | **gros** (≈ 2-3 semaines) | **la meilleure** (profondeur + vecteurs) ; HUD imparfait au début | réduite par Reflex, mais pas nulle | RTX 40 (×2), RTX 50 (×2 à ×6), jeux avec DLSS seulement |
| FSR 3.1 FG | gros (proche de DLSS-G, sans Reflex) | bonne, en dessous de DLSS-G | moyenne | toutes les cartes, jeux avec DLSS seulement |
| Lossless Scaling | aucun | moyenne | moyenne à forte | tout le monde (payant) |

---

## 6. Plan recommandé

### Étape 0 : sans code, dès demain

1. Noter **la carte exacte du PC** (RTX 40 ou 50 ?) et la version du pilote. Tout le reste en dépend.
2. Essayer **Smooth Motion** sur `Cervin.exe` avec Mario Kart World, « Génération d'images » sur **Off** dans Cervin. Essayer avec et sans VSync, avec et sans G-SYNC. Noter la fluidité, le HUD, la latence ressentie et les i/s (overlay NVIDIA, Alt+R).
3. Comparer avec « Cervin (tous jeux) ».

Si Smooth Motion suffit au propriétaire, on peut s'arrêter là : il suffira d'ajouter une ligne d'aide dans les réglages.

### Étape 1 : prototype DLSS-G (si le propriétaire le veut)

Ordre conseillé, avec un test sur le PC RTX après chaque point :

1. **Fichiers NVIDIA** (`nvidia_dlss_panel.cpp`) : sortir aussi du zip du SDK `sl.dlss_g.dll`, `sl.reflex.dll`, `sl.pcl.dll`, `sl.common.dll` et `nvngx_dlssg.dll` (à confirmer d'après le contenu du zip v2.14.16), en vérifiant la signature NVIDIA comme pour l'interposer. **Rien n'est ajouté au dépôt** : tout est téléchargé sur le PC de l'utilisateur.
2. **Démarrage** (`streamline.cpp` / `.h`) : charger `kFeatureDLSS_G`, `kFeatureReflex` et `kFeaturePCL` quand le réglage le demande ; accepter les files en plus au lieu de revenir à FSR 3.1 ; exposer les files demandées ; accrocher `vkCreateWin32SurfaceKHR` et `vkDestroySurfaceKHR` ; ajouter `IsDlssFrameGenAvailable()`.
3. **Device** (`vulkan_common/vulkan_device.cpp`, `GetDeviceQueueCreateInfos` et la création du device) : créer les files en plus (et la file de flux optique si elle est demandée), puis remplir les indices dans `sl::VulkanInfo`.
4. **Reflex / PCL** (nouveau `vulkan_common/streamline_reflex.*` ou ajout dans `streamline.cpp`) : jeton par image, `slReflexSetOptions`, `slReflexSleep` et les marqueurs placés comme au §4.1.
5. **Entrées** (`vk_streamline_dlss.*`, `vk_texture_cache.cpp`) : au moment de l'appel DLSS, copier la profondeur et les vecteurs dans des images de Cervin, et préparer les constantes. Tout cela est rangé avec le jeton dans la structure `Frame`.
6. **Affichage** (`vk_present_manager.*`, `vk_swapchain.*`) : sur le fil d'affichage, juste avant le present : `slSetConstants`, étiquettes (profondeur, vecteurs, sous-rectangle du back buffer), `slDLSSGSetOptions`. Couper `PaceFrame` et `FrameGen` quand DLSS-G est actif ; forcer un mode d'affichage compatible ; couper DLSS-G avant chaque recréation de la swapchain.
7. **Images sans DLSS** : passer en `eOff` (avec `eRetainResourcesWhenOff`) après quelques images sans appel, et rallumer après quelques images avec. En écran partagé (plusieurs appels) : off.
8. **Barre d'état** : afficher `DLSSGState.status` et `numFramesActuallyPresented` (par exemple « DLSS-G ×2 »).

**Réglages à ajouter :**
- `FrameGeneration { Off, Cervin, NvidiaDlss }`, avec la nouvelle valeur **à la fin** (les configs enregistrent l'indice), libellé « NVIDIA DLSS (jeux avec DLSS, RTX 40/50) ». Ce choix n'est proposé que si le DLSS NVIDIA est activé.
- `dlss_frame_gen_count` : ×2 / ×3 / ×4 / ×6, limité par `numFramesToGenerateMax` (×2 sur RTX 40).
- Éventuellement `nvidia_reflex` (Off / On / On + Boost), et un texte d'aide sur VSync / G-SYNC.
- Traductions dans `src/qt_common/config/shared_translation.cpp`.

**Fichiers touchés (estimation) :** `streamline.cpp/.h`, `streamline_api.h`, `vulkan_device.cpp`, `vk_streamline_dlss.cpp/.h`, `vk_texture_cache.cpp/.h`, `vk_present_manager.cpp/.h`, `vk_swapchain.cpp`, `settings.h`, `settings_enums.h`, `shared_translation.cpp`, `nvidia_dlss_panel.cpp`, la barre d'état (`DlssStatus`).

### Risques

- **Matrices « identité » refusées** ou mauvaise qualité → le premier test à faire, avant tout le reste du travail.
- **Pas de VSync de l'appli sous Vulkan avec DLSS-G** → déchirure de l'image sans G-SYNC.
- **Les files Vulkan en plus** changent la création du device pour *tous* les utilisateurs NVIDIA qui ont le DLSS activé : à n'activer que si DLSS-G est choisi.
- Le HUD de Mario Kart World pourra « baver » tant qu'il n'y a pas de masque.
- L'équilibre de cadence actuel (pacer, travail du propriétaire du 30 nov. sur la chute de 60 à 40 i/s) peut être remis en cause.
- Les versions de pilote et de Streamline changent vite : relire le guide DLSS-G avant de coder.

### Comment tester sur le PC RTX

- Journaux : `EDEN_NX2_DLSS_LOG=1` (2 = Streamline en mode détaillé). Chercher « common constants cannot be found », `eFailCommonConstantsInvalid` et `eFailReflexNotDetectedAtRuntime`.
- Pour la mise au point, les DLL « development » du SDK (dossier `bin/x64/development`) affichent une incrustation et des messages en plus. Ne jamais les livrer.
- Mesurer avec l'overlay NVIDIA (Alt+R : i/s affichées et latence PC), ou avec PresentMon / FrameView.
- Scénarios Mario Kart World :
  - course en solo ;
  - menus et passage menu → course ;
  - pause ;
  - replay (coupures de caméra) ;
  - écran partagé ;
  - redimensionner la fenêtre et passer en plein écran ;
  - activer et désactiver le réglage pendant le jeu ;
  - avec et sans G-SYNC.
- Toujours comparer avec : DLSS-G off, « Cervin (tous jeux) » et Smooth Motion.

---

## 7. Sources

Streamline (NVIDIA, GitHub) :
- Dépôt et versions : https://github.com/NVIDIA-RTX/Streamline, https://github.com/NVIDIA-RTX/Streamline/tags, https://github.com/NVIDIA-RTX/Streamline/releases/tag/v2.14.1, https://github.com/NVIDIA-RTX/Streamline/releases/tag/v2.11.1
- Guide DLSS-G : https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuideDLSS_G.md
- Guide général et accrochage manuel : https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuide.md, https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuideManualHooking.md
- Reflex et PCL : https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuideReflex.md, https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuidePCL.md
- En-têtes : `include/sl_dlss_g.h`, `include/sl_consts.h`, `include/sl_helpers_vk.h`, `include/sl_hooks.h`, `include/sl_pcl.h` dans le même dépôt
- Guide DLSS-G v2.0.0 (Vulkan déjà décrit) : https://github.com/NVIDIA-RTX/Streamline/blob/v2.0.0/docs/ProgrammingGuideDLSS_G.md

NVIDIA (pages lues via des résultats de recherche, à revérifier) :
- DLSS 4 / Multi Frame Generation : https://www.nvidia.com/en-us/geforce/news/dlss4-multi-frame-generation-ai-innovations
- DLSS 4.5 (CES 2026) : https://blogs.nvidia.com/blog/dlss-path-tracing-g-sync-pulsar-ces-2026
- Smooth Motion sur RTX 40 : https://www.nvidia.com/en-us/geforce/news/nvidia-app-global-dlss-overrides-rtx-40-series-smooth-motion
- Smooth Motion et Vulkan : https://www.khronos.org/news/permalink/nvidia-adds-vulkan-support-to-smooth-motion-frame-generation-a-boost-for-many-games-and-emulators
- Smooth Motion sous Linux : https://download.nvidia.com/XFree86/Linux-x86_64/580.126.18/README/nvpresent.html

AMD FidelityFX :
- SDK et versions : https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK, https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/releases/tag/v1.1.0
- Swapchain de génération : https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/blob/v1.1.4/docs/techniques/frame-interpolation-swap-chain.md
- Génération d'images FSR 3 : https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/blob/v1.1.4/docs/techniques/super-resolution-interpolation.md

Autres émulateurs :
- RPCS3 et FSR 3 : https://forums.rpcs3.net/showthread.php?tid=206761
- Outils externes : https://emulation.gametechwiki.com/index.php/PlayStation_3_emulators

**Non vérifié** (sites NVIDIA, AMD et presse inaccessibles depuis l'environnement de l'étude ; ces informations viennent de résumés de recherche) :
- la première version officielle de DLSS-G sous Vulkan ;
- le pilote minimum pour DLSS-G sous Vulkan ;
- si la file de flux optique est encore utile avec DLSS 4 ;
- le comportement avec des matrices identité ou des étiquettes manquantes ;
- une façon pour une appli d'allumer Smooth Motion ;
- les limites officielles de Smooth Motion.
