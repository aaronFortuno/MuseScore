# MuseScore Studio Personal · Cantai 0.22.9 · Windows x64

Aquesta [branca d’integració](https://github.com/aaronFortuno/MuseScore/tree/studio-personal) combina [Cantai Manager](https://github.com/aaronFortuno/MuseScore/tree/cantai) amb [els estils de connexió entre pentagrames](https://github.com/aaronFortuno/MuseScore/tree/codex/independent-barline-connectors). És una compilació experimental de MuseScore Studio 5. Les branques de les contribucions a MuseScore continuen separades.

## Canvis de la 0.22.9

Obre **Àudios → Vincles → Ubicacions** o **Àudios → Disc → Ubicacions**. **Per revisar** agrupa els registres antics, les identitats incompletes i les còpies amb ID compartit. **Totes** inclou també les ubicacions identificades. El punt marca el document obert. Prem una fila per consultar els identificadors complets. El codi del camí és una empremta local i no permet reconstruir la ruta.

Si conserves el fitxer original a la seva ubicació antiga, obre’l amb Cantai i deixa que acabi la lectura. Si el gestor pot identificar-lo, el registre s’actualitza. Un canvi de carpeta anterior al primer registre físic pot continuar pendent. Aquesta vista no fusiona ni oblida documents.

A **Disc → Preses òrfenes**, quan hi ha més d’un origen pots filtrar per obra. Les preses que havien pertangut a més d’una obra apareixen a **Diverses obres** i queden fora de les seleccions d’una sola obra. Canviar de filtre desmarca la selecció. **Revisa les ubicacions** indica que almenys un origen necessita revisió i impedeix enviar aquella presa a la paperera.

## Canvis de la 0.22.8

Si la presa fixada d’un fragment deixa d’encaixar, perd el WAV o canvia de data, el gestor prova les altres preses del mateix fragment amb contingut verificat. A **Llista → Tots** veuràs **Alternativa**. L’identificador de la càpsula explica la substitució. La tria fixada continua desada i es recupera quan torna a ser vàlida. Si cap presa supera les comprovacions, revisa l’avís. No es demana cap síntesi.

A **Àudios → Vincles**, un canvi de nom o de carpeta al mateix volum NTFS local conserva la identitat i les instantànies si el gestor ja havia observat el fitxer amb aquesta versió i pot verificar-lo. Una còpia amb el mateix ID queda registrada com a fitxer diferent. Els fitxers amb ID compartit continuen compartint les preferències de reproducció. Si hi ha ubicacions antigues sense dades suficients, el gestor les manté separades. En trasllats entre discs no es pot confirmar la continuïtat del fitxer.

## Canvis de la 0.22.7

A **Llista** i **Selecció**, tria **Falten** per generar àudios, **Per revisar** per localitzar els avisos de vinculació o **Tots** per consultar també els fragments amb so. Si un fragment té un avís i li falta l’àudio pot aparèixer als dos primers filtres. Un fragment cobert per una altra presa compatible pot tenir una **Candidata** sense tenir cap vincle propi. Això sol no és un error.

La fletxa de cada fila obre la càpsula sobre la partitura. Prem **Esc** per tornar al mateix filtre amb les marques que encara siguin vàlides. A **Per revisar** pots llegir el motiu de l’avís i obrir la càpsula per tornar a comprovar el vincle. Aquest filtre amaga els controls de generació en lot.

Si el **!** correspon a un altre fragment de la frase agrupada, en fixar la càpsula veuràs els seus compassos i l’inici de l’identificador. Prem aquest botó per obrir el fragment afectat. No s’envia cap petició a Cantai.

## Canvis de la 0.22.6

Passa el ratolí per un fragment per veure’n les preses. La fletxa circular genera una presa nova. Si hi veus **×2**, s’enviaran dos fragments de la mateixa frase. El número en violeta indica el torn a la cua i el percentatge en verd blavós indica el progrés del fragment actiu.

Tria una presa per escoltar-la i accedir al cadenat, l’estrella, la comparació i la paperera. La confirmació d’eliminació es manté. Si la càpsula mostra un **!**, fes-hi clic per consultar el motiu i tornar a comprovar el vincle.

Desplega **Cua** per avançar una petició, saltar l’activa o aturar-les totes. Les confirmacions breus es tanquen soles. Els errors i els avisos que requereixen una decisió no tenen temporitzador.

## Canvis de la 0.22.5

Amb la reproducció aturada, **Alt + ↑** i **Alt + ↓** fan sonar la nota a la qual arribes dins d’un acord o en passar a una altra veu. **Ctrl + Alt + ↑** i **Ctrl + Alt + ↓** fan el mateix en saltar als extrems de l’acord. Si arribes a un silenci o et quedes a la mateixa nota, no sona res.

S’utilitza la mateixa preescolta que en fer clic. Es respecta la preferència de MuseScore de reproduir notes durant l’edició. La preescolta no posa cap fragment a la cua de Cantai.

## Canvis de la 0.22.4

La barra manté a mà el mode de síntesi, **Genera en lot** i el recompte de fragments vinculats. El recompte exclou els avisos de selecció sense fragment reproduïble.

Les quatre icones entre **Genera en lot** i **…** obren, per ordre, la selecció, la llista de fragments, les preses de la partitura i les dinàmiques. En una vista estreta trobaràs aquestes accions a **…**. En una vista molt estreta el signe **+** activa la generació en lot.

A **…** també pots mostrar els ID dels fragments i revisar les preses inactives abans de confirmar la neteja.

## Canvis de la 0.22.3

Cantai de vegades afegeix un so breu amb l’altura de l’última nota per pronunciar la consonant final d’una síl·laba. El gestor ara reconeix també el fonema `ch` davant d’un silenci, tant en passatges sil·làbics com en melismes. La comprovació de la melodia conserva les notes repetides amb vocal pròpia.

Si una presa existent havia quedat sense vincular per aquest motiu, torna a obrir la partitura. El gestor revisarà la presa automàticament sense demanar una altra síntesi.

## Canvis de la 0.22.2

A la barra de Cantai, prem la icona *f* o obre **… → Dinàmiques de les preses locals**. Pots escoltar un passatge en bucle i moure els lliscadors mentre sona. Per fer un ajust fi utilitza les fletxes del camp numèric. Els sis controls admeten valors de −48 a 0 dB en passos de 0,5 dB. A 0 dB la presa conserva el seu volum original.

| Dinàmica | *pp* | *p* | *mp* | *mf* | *f* | *ff* |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Guany inicial en dB | −19 | −14 | −9 | −4 | −2 | 0 |

- **Desfés els canvis** recupera els valors que hi havia en obrir el panell. **Valors inicials** recupera la taula anterior.
- El gestor desa els ajustos automàticament a `cantai-dynamics.ini` al perfil local. En tancar el panell amb la creu, fent clic fora o prement Esc, es conserven els canvis.
- L’escala afecta les preses locals de totes les partitures del perfil. Cada veu segueix la seva corba d’automatització. Els crescendos i diminuendos passen pels nivells intermedis en dB. Sense corba la presa conserva el nivell original.
- Els ajustos no modifiquen la partitura ni els WAV i no desencadenen cap síntesi. La preescolta d’una presa aïllada continua reproduint el fitxer original.

Per provar-ho, posa *pp* a l’acompanyament i *mf* a la melodia. Si l’acompanyament tapa la melodia, abaixa només el lliscador *pp*. Prem **Desfés els canvis** per comparar el resultat amb l’equilibri anterior.

## Canvis de la 0.22.1

**Dinàmiques.** Les preses locals segueixen la corba de dinàmica de cada veu durant la reproducció. Pots modificar l’equilibri entre melodia i acompanyament sense regenerar els WAV. La corba s’aplica a la mescla de la partitura. El timbre, el fitxer original i la preescolta aïllada es mantenen. Per comparar dues veus prova *pp* i *mf* al mateix compàs. Amb el mateix àudio de partida la diferència és de 15 dB. Sense corba es conserva el nivell original.

**Preses òrfenes.** A **Cantai → Revisa les preses de la partitura → Disc** veuràs el botó **Preses òrfenes** quan n’hi hagi. Obre’l per consultar l’obra, el codi del fragment, el pentagrama, la veu i els compassos quan constin a l’historial. Una presa compartida conserva la llista d’orígens. Les lectures antigues poden mostrar només l’identificador i el codi.

1. Atura la reproducció i espera que acabi la cua. Selecciona una o diverses preses verificades.
2. Prem **Revisa la selecció** i comprova les obres, el nombre de WAV i l’espai que ocupen. El gestor només coneix el perfil local.
3. Prem **Envia a la paperera** per confirmar. Si algun vincle, protecció o fitxer ha canviat, revisa el resultat i actualitza la llista.

Per recuperar una presa, restaura tots els seus WAV des de la Paperera del Windows abans de buidar-la. Això recupera els fitxers. Si la presa ja havia perdut el vincle, recuperar els WAV per si sol no el restableix.

## Canvis de la 0.22.0

A **Cantai → Revisa les preses de la partitura → Disc** pots consultar les preses de les partitures conegudes pel perfil local, incloses les que tens tancades. Cada lectura completa actualitza l’historial a `cantai-inventory.sqlite3`, al costat de `cantai-favourites.ini`. La primera lectura estableix el punt de partida. Les lectures següents permeten detectar canvis de vinculació.

- **Vincles compartits o anteriors** inclou les preses registrades amb més d’una obra, còpies ambigües o vincles anteriors diferents dels actuals. El recompte ja forma part de les preses registrades.
- **Possibles òrfenes per revisar** mostra preses que havien tingut un vincle conegut, l’han perdut i conserven els mateixos noms de WAV, mides i dates de modificació. Consulta l’identificador i les obres associades abans de decidir què ha passat.
- **Origen desconegut** inclou els WAV que no podem atribuir amb prou garanties. Una obra que no ha passat per aquest perfil pot tenir vincles que desconeixem.

**Disc** és de consulta. La neteja continua limitada a l’obra oberta i respecta els vincles anteriors amb altres obres. Si falla la lectura de l’historial, actualitza l’inventari abans de tornar a intentar la neteja.

## Canvis de la 0.21.9

Per fer neteja en acabar una obra, atura la reproducció i espera que acabi la cua. A la barra de Cantai, prem **… → Neteja de preses inactives**. Comprova l’obra, les preses, el nombre de WAV i l’espai que ocupen. Si hi estàs d’acord, prem **Mou a la Paperera**. Per triar les preses una per una prem la icona de l’ona d’àudio.

La neteja ràpida inclou les versions inactives verificades de la partitura general oberta. També pot incloure frases que han canviat de límits. La confirmació indica quantes preses no tenen substituta directa. Si més endavant tornes a una versió anterior de la partitura pot caldre generar l’àudio de nou.

El gestor conserva totes les capes d’una presa activa i respecta les preferides, proteccions, tries explícites, instantànies i referències compartides. Necessita una partitura desada amb vincles actius i identificació inequívoca. Les dades incompletes o sense procedència verificable i la memòria cau general queden fora de la selecció. Es comprova que la reproducció prevista continuï igual abans de retirar cap fitxer.

La Paperera de Windows ocupa espai fins que la buides. Si s’interromp el procés, comprova el recompte de WAV traslladats i actualitza l’inventari. El registre de peticions es conserva.

## Canvis de la 0.21.8

La pantalla d’inici indica la versió de Studio Personal sota la versió de MuseScore. El paquet i la pantalla comparteixen el mateix número de versió.

Al gestor de preses, **Disc** mostra els WAV locals de totes les obres i compta una sola vegada cada carpeta compartida. Distingeix les preses registrades, les que es conserven sense fragment, les que no tenen cap referència coneguda i la memòria cau general. Les peticions sense WAV poden estar pendents, haver fallat o haver perdut els fitxers. La vista és de lectura i no autoritza la retirada global.

A **Vincles** es veu quantes preses tenen àudio i quants fragments tenen més d’una presa pròpia amb àudio. Són relacions històriques. Per recuperar espai, obre cada obra, espera que acabi la cua i revisa les alternatives que es poden retirar a la llista de preses. La xifra de la vista Disc correspon només a l’obra oberta.

## Canvis de la 0.21.7

Quan un calderó, una pausa o un canvi de tempo anterior desplaça una frase sencera, el gestor torna a comprovar les preses manuals del mateix interval i veu. Si només ha canviat el moment d’entrada, col·loca els WAV a la posició nova. No envia peticions a Cantai. L’avís de fragment desactualitzat apareix un cop feta la comprovació.

- Els intervals entre notes, les durades, les altures, la lletra, la posició de les síl·labes i els guionets es comproven dins del fragment. Es manté el desfasament entre les parts d’una presa dividida.
- Les preses antigues es comproven amb l’entrada original de les dades de síntesi. Quan el vincle es verifica, el gestor desa els temps per poder distingir un desplaçament dels arrodoniments del rellotge de reproducció. Conserva la tria, l’empremta original i els fitxers d’àudio.
- Si l’interval escrit canvia, falten dades o no es pot verificar la coincidència, el gestor no trasllada la presa. El canvi tampoc no busca coincidències entre fragments diferents. Després de la revisió, torna a iniciar la reproducció per carregar els vincles actualitzats.

## Canvis de la 0.21.6

- Quan el motor anuncia que ha acabat una presa individual, el gestor comprova els WAV i les dades de síntesi en segon pla. Si falten fitxers o encara s’estan escrivint, repeteix la lectura fins a quatre vegades durant uns quatre segons. La cua continua després de la comprovació. No es demana una segona síntesi.
- Cada capa es comprova amb la seva parella de durada i marge inicial. Si una tria fixada ha desaparegut o ha canviat, comprova-la a la càpsula. Pots triar una altra presa o obrir l’identificador i prémer **Desfés la tria**. Es mantenen les proteccions.
- En revisar els vincles, el gestor reutilitza les mostres en memòria dels WAV que conserven el camí, la mida, la data de modificació i el marge inicial. Torna a comprovar les notes, la lletra i la posició. La reproducció en curs conserva els seus àudios fins que tornis a iniciar-la.

## Canvis de la 0.21.5

- El cursor de reproducció consulta la maquetació vigent a cada actualització. Això evita reutilitzar referències a sistemes o pàgines anteriors en desar o reprendre la reproducció.
- Entrar en mode d’escriptura de notes desactiva **Genera en lot**. La tecla **Esc** torna a sortir de l’escriptura. Les peticions que ja són a la cua continuen.
- Si un canvi de ritme desplaça els límits d’un fragment, Cantai conserva les preses antigues però deixa d’incloure l’interval anterior al grup de regeneració quan ja no comença i acaba en notes senceres. Si desfàs el canvi, les preses tornen a aparèixer. Les preses amb els límits vigents continuen passant les comprovacions de notes i lletra.

## Ús diari

1. Extreu el ZIP complet a una carpeta estable i tanca les altres instàncies de MuseScore Studio 5.
2. Obre `bin\MuseScoreStudio5.exe` directament. Per crear la icona **MuseScore Studio - Cantai** a l’escriptori, executa una vegada `Crea-drecera.cmd` o crea una drecera de Windows a l’executable. Conserva l’executable al costat de les biblioteques.
3. En obrir el programa, Cantai comença en mode manual. El perfil, les preferències i la memòria cau es comparteixen amb la versió de desenvolupament de MuseScore Studio 5. No s’associen els fitxers de partitura a aquesta versió.
4. Per provar els estils, obre `Barlines.mscx`. Selecciona una barra de compàs normal, discontínua o de punts. A **Propietats**, activa la connexió amb el pentagrama següent i tria **Estil de connexió**. Pots mantenir el tipus de la barra o aplicar una línia contínua, discontínua o de punts només entre pentagrames.

Desa una còpia de les obres abans d’editar-les. Altres versions poden ignorar la propietat `spanStyle` o perdre-la quan tornis a desar. Si comparteixes la partitura i vols conservar l’aspecte, exporta també un PDF.

### Drecera estable per a diverses versions de Windows

Si conserves diverses versions, executa una vegada `cantai/Build-StudioLauncher.ps1` des de PowerShell. Per defecte crea el llançador i la drecera a la carpeta que conté el repositori. Amb `-Destination` pots triar una altra carpeta existent.

Mou només **MuseScore Studio Personal.lnk** a l’escriptori. Deixa `MuseScore-Studio-Launcher.exe` al costat de les instal·lacions. Extreu cada ZIP complet en aquesta mateixa carpeta i conserva el nom `MuseScore-Studio-Personal-X.Y.Z-Windows-x64` o utilitza `studio-X.Y.Z`. El llançador també admet la carpeta antiga `studio-install`.

Cada obertura selecciona la versió local més alta que té els fitxers bàsics. Els ZIP sense extreure, les compilacions de prova i les subcarpetes més profundes queden fora de la cerca. Tanca la versió oberta abans de canviar de versió. Per tornar a una versió concreta, obre directament el seu `bin\MuseScoreStudio5.exe`.

## Regenerar una frase completa

Si una presa curta queda dins d’una sola frase de la mateixa veu i pentagrama, veuràs una única marca a la partitura. Prem la fletxa circular per generar tota la frase. El gestor prepara les peticions juntes i les processa en ordre, primer la frase i després les preses curtes. Si alguna petició no es pot preparar, el gestor no n’afegeix cap. El mode de lots continua demanant només els fragments sense àudio.

Per corregir només una part, obre **Opcions de síntesi** amb la fletxa petita, tria els compassos i prem **Nova presa només d’aquest fragment**. També pots modificar la grafia. Les notes simultànies que comparteixen síl·laba es tornen a sintetitzar juntes. Cada fragment conserva les seves versions i les tries fixes.

La cua mostra el progrés de cada petició. Si el motor en falla una o l’atures, es conserven les preses ja acabades. Pots repetir només la part pendent. Les seleccions temporals i els fragments que travessen diverses frases queden fora de l’agrupació automàtica.

## Quan una síl·laba sona malament

La 0.21.2 tanca la paraula al final de cada petició manual, també en les peticions en lot. Si la partitura continua la paraula al fragment següent, el gestor conserva els guionets interns i treu només la indicació de continuació de l’última síl·laba enviada. La partitura i les preses existents es mantenen intactes. Per sentir el canvi cal demanar una presa nova amb la fletxa circular.

Per provar una altra grafia en un fragment ja generat, obre la fletxa petita al costat de **Nova presa**. Edita el text mantenint una entrada per síl·laba separada amb la barra vertical | i prem **Nova presa amb aquesta lletra**. La variant conserva els temps de les síl·labes. S’aplica a tot el fragment de la veu seleccionada, incloses les notes simultànies d’un acord. Els altres botons continuen utilitzant la lletra original. El gestor identifica la variant com a **Pronúncia de prova**. Si ja hi ha una tria fixa, escolta la nova presa i selecciona-la explícitament per utilitzar-la en la reproducció.

El gestor comprova els vincles i l’alineació de les notes. Per validar la pronunciació cal escoltar la presa. El motor de síntesi decideix quins fonemes genera a partir del text rebut.

## Revisió dels vincles en obrir una partitura

La 0.21.1 torna a comprovar les preses existents sense demanar cap síntesi. Reconeix consonants que Cantai escriu com una nota breu abans d’una pausa, també entre dues paraules. Quan hi ha una respiració escrita i el contingut coincideix amb el de la petició, admet un marge més gran en la durada i la represa.

Si dues línies d’un acord sostingut tenen la mateixa durada, el gestor compara l’altura en cinc punts de cada WAV. Només les vincula si pot distingir les notes i hi ha totes les capes. Si la identificació és ambigua, manté l’avís. Escolta l’acord a la partitura abans de descartar cap alternativa.

Quan una presa només encaixa si el gestor interpreta una «y» o una «w» breu com a part de la síl·laba anterior, la tria automàtica dona preferència a les alternatives que encaixen sense aquesta interpretació. Pots fixar qualsevol de les dues des de la càpsula.

## Partitures i instantànies de vincles

1. Obre i desa cada partitura amb un nom diferent. Deixa que el gestor acabi de revisar les preses. A **Àudios → Vincles**, el punt marca la partitura oberta. Les peces antigues poden aparèixer amb l’ID fins que les tornis a obrir.
2. El recompte de preses inclou les sol·licituds registrades, encara que no hagin acabat. La línia de WAV mostra els fitxers trobats i la mida al disc. Un mateix àudio pot aparèixer en més d’una peça. Evita sumar les mides per calcular l’espai que es pot alliberar.
3. Atura la reproducció i espera que acabi la cua. Prem **Desa els vincles**. El número indica quants fragments a demanda quedaran registrats. La instantània és local i conserva referències als WAV. Si esborres els fitxers fora del gestor o buides la memòria cau, no en podràs recuperar el so amb aquesta funció.
4. Si canvies de presa, tria la instantània per data i prem **Restaura**. En confirmar, el gestor prova la reproducció internament, desa els vincles actuals si n’hi ha i fixa les preses de la instantània. Per tornar a la tria automàtica d’un fragment, treu-ne la selecció fixa des de la càpsula. Les notes, els WAV i les altres partitures es mantenen.
5. La paperera de la instantània elimina només aquell registre. A **Àudios**, revisa les alternatives abans de moure-les a la paperera de Windows. El gestor conserva les preses compartides, vinculades, protegides, preferides o guardades en instantànies. Amb diversos fitxers o ubicacions sense verificar per al mateix ID, es bloquegen la restauració i la neteja.

L’inventari només coneix les referències d’aquest perfil. No pot determinar si una altra instal·lació o una còpia que encara no s’ha obert fa servir el mateix àudio.

## Abans d'enviar tota la partitura

A la 0.20.0, quan la partitura té alguna pista de Cantai, **Cancel·la** és l’opció predeterminada en aquestes situacions.

- **Processa sons en línia** demana confirmació i indica el nombre de pistes de sons en línia. Si acceptes, MuseScore les envia totes al motor una vegada, encara que hagis seleccionat uns quants compassos. El motor pot reutilitzar àudios o generar-ne de nous. L’ordre no activa el processament automàtic ni esborra la memòria cau.
- **Manual → Auto** i l’activació del processament en segon pla a **Preferències** avisen que la configuració afecta tot MuseScore. Tornar a Manual és immediat quan el reproductor i la cua estan aturats.
- L’ordre d’esborrar la memòria cau manté el seu avís propi. Si l’acceptes, MuseScore pot reiniciar el processament.

Per treballar només amb un fragment, conserva el mode Manual i utilitza la fletxa circular de la càpsula o la selecció per lots. Aquestes peticions no obren l’avís global. Cancel·lar l’avís evita l’enviament nou. No atura feines que el motor ja havia rebut ni restaura preses.

## Compatibilitat de les preses

La 0.19.6 revisa les preses existents en obrir la partitura. Quan els dos canals d’un WAV són idèntics mostra per mostra, el gestor en conserva un a la memòria i el reprodueix pels dos canals. Si difereixen, conserva tots dos. El límit de 256 MiB s’aplica a les mostres en memòria i el gestor avisa si s’exhaureix. Els WAV del disc queden intactes.

També es reconeixen les respiracions dins d’una frase si la nota següent entra a temps. En acords que Cantai reparteix en línies simultànies, el gestor comprova que cada nota escrita es pugui assignar una sola vegada i que cada línia tingui àudio identificable a la mateixa presa. A la partitura sonen juntes. La preescolta manté cada WAV separat.

La 0.19.5 reconeix les preses que Cantai divideix en diverses frases, per exemple en una cesura. Obre la partitura i espera la revisió dels vincles. Per a cada presa individual amb les mateixes notes i lletra, el gestor verifica que les frases cobreixin totes les notes en ordre i que els WAV corresponguin inequívocament a cada frase. Conserva la pausa entre frases. Si falta una frase o hi ha ambigüitat, el gestor avisa i evita activar una presa incompleta.

En una presa dividida, cada número correspon a una frase i les lletres indiquen les capes d’aquella frase. El detall mostra «Frase 1 de 2», per exemple. La preescolta reprodueix el WAV seleccionat. **✓** fixa la capa triada i completa les altres frases amb una capa disponible de la mateixa presa. Els números en verd indiquen les frases actives. Per eliminar-ne un WAV cal desfer la tria de la presa. **Revisa els vincles** torna a comprovar els fitxers i mostra el resultat a la càpsula, sense demanar cap renderització.

La 0.19.4 mostra el motiu del signe **!** en passar per sobre del fragment. **Revisa els vincles** torna a llegir les dades desades de la partitura sense demanar cap síntesi. Si has canviat la lletra o les notes, desfés el canvi o genera una presa nova amb la fletxa circular. Si les dades de síntesi són incompletes o no coincideixen amb el WAV, espera que acabi la petició i revisa els vincles. Si l’avís persisteix, escolta la presa per separat i demana’n una de nova si cal. El gestor conserva l’anterior. Quan hi ha diversos avisos, es mostra el de la presa fixada o el de la més recent amb àudio. Cada número permet consultar-ne el motiu específic.

La 0.19.3 reconeix el grup consonàntic final «v r» i una última nota que Cantai escurça abans d’una respiració o cesura. Aquesta tolerància de durada només s’aplica a preses individuals amb l’empremta original de notes i lletra intacta. Torna a obrir la partitura per comprovar els vincles amb els WAV que ja tens.

La 0.19.2 manté la lletra i els vincles del pentagrama següent quan canvies una indicació de so o idioma. Si vas veure avisos de lletra desactualitzada en una veu veïna, torna a obrir la partitura abans de demanar cap presa. Canviar la indicació d’idioma no altera els WAV desats. Per escoltar la nova pronunciació, demana una presa només dels fragments de la veu i del passatge que vulguis canviar.

La 0.19.1 corregeix la vinculació de preses amb una consonant final després d’un melisma. Torna a obrir la partitura i espera que s’actualitzi el comptador de Cantai. El gestor torna a comprovar les preses existents sense modificar els WAV. La compilació de Windows comprova aquests casos amb dades sintètiques abans de compilar MuseScore.

## Prova amb el ZIP de Windows

1. Instal·la MuseHub, MuseSounds i Cantai amb el teu compte. Comprova que tinguis disponible la veu *Ottetto: Choir Sopranos* i el motor local.
2. Extreu tot el ZIP a una carpeta nova. Tanca les altres instàncies de MuseScore Studio 5 i obre **bin\MuseScoreStudio5.exe**. Conserva el nom de l'executable.
3. Obre **T12-L-01-independent.mscz**. Si cal, assigna la veu de Cantai al mesclador. Activa **Cantai** i comprova que el mode sigui **Manual**.
4. Demana una presa del fragment del compàs 5. La veu superior té «Can-ta» i la inferior «Vo-la». Comprova el resultat al menú i després en la reproducció conjunta. El resultat sonor amb el motor real està pendent de validació.
5. Torna a obrir la mateixa partitura i comprova el vincle. Prova una segona presa, escolta les dues i protegeix la que prefereixis abans de revisar **Àudios**.

En mode manual, un fragment sense presa vinculada pot quedar mut, també a l'exportació. El programa desactiva el processament automàtic en segon pla i aquesta preferència es pot conservar al perfil de MuseScore 5. Les versions poden compartir configuració i memòria cau. Treballa amb còpies i evita la neteja per lots fins que hagis comprovat què està vinculat.

El ZIP d'ús personal conté el programa compilat i la prova sintètica. Les veus, les llicències de Cantai, les preses i els vincles locals no es transfereixen. El botó **Download ZIP** del repositori només descarrega codi font i no inicialitza els submòduls.

## Language and keyboard access

Cantai follows the language in MuseScore’s general preferences. Restart MuseScore after a change. The controls support Catalan, English, French and Spanish. Other languages use English unless MuseScore loads a supported fallback. Changing the interface language does not translate lyrics or change the singing language.

Use the list icon or **Cantai → … → Cantai fragments** in narrow windows, choose a passage and select **Open fragment**. Use MuseScore’s panel navigation and arrow keys to reach the controls. Press **Enter** to activate a button. In **List**, use Left and Right to move through the rows. Press Enter for details or Right and Enter to open a fragment directly. Press **Esc** to go back one level at a time. In manual mode, generate missing takes before exporting.

## Idioma i teclat

La interfície segueix l’idioma de les preferències generals de MuseScore. Reinicia el programa després de canviar-lo. La lletra, l’idioma de cant i les vinculacions de les preses es mantenen. Per accedir als fragments amb el teclat, entra al panell **Cantai** amb la navegació de MuseScore, utilitza les fletxes i activa els botons amb **Retorn**. A **Llista** tria el passatge i prem **Obre el fragment**. En obrir **Llista** amb Retorn, el focus passa al primer passatge. Amb **←** i **→** et pots moure entre files. Prem **Retorn** per desplegar-ne una o **→** per arribar a **Obre el fragment**. Prem **Retorn** i utilitza les fletxes per recórrer la càpsula. **Esc** desfà un pas cada vegada i et permet tornar a la fila i, després, a la barra.

En seleccionar una presa, el botó ★ marca o desmarca la mostra seleccionada com a preferida. Si hi ha diverses capes, comprova la lletra seleccionada. El clic dret continua disponible. Marcar una preferida evita que s’elimini i conserva la tria de reproducció.

## Controls sobre la partitura

Prem **Cantai** per desplegar la barra. El recompte indica quants fragments tenen àudio vinculat. Passa el ratolí per les icones per consultar-ne la funció. Les accions que no hi caben apareixen al menú **…**.

| Indicador | Significat |
|---|---|
| Cercle buit | El gestor no ha pogut vincular una mostra amb prou confiança. Pot haver-hi àudio al disc. |
| Cercle ple o càpsula amb codi | Hi ha una mostra vinculada. El color correspon a la veu. |
| Signe d'admiració | Ha canviat la partitura. Comprova la lletra i les notes abans de regenerar la presa. |
| Número verd | Aquesta presa sona a la partitura. El detall de la capa indica si està fixada. |
| Vora turquesa | La presa està protegida. |

Passa el ratolí per damunt d'un fragment per veure'n els controls. Fes clic per mantenir-los oberts. Prem la **fletxa circular** per enviar immediatament una presa nova. Si ja n’hi ha una en curs, la nova es posa a la cua. Durant l’espera o la síntesi, l’indicador de progrés ocupa el lloc del botó. La fletxa petita del costat obre el reintent amb memòria cau i, si escau, l’opció **Sense Ooh**. La paperera continua demanant confirmació. També pots obrir **Llista**, triar un passatge i prémer **Obre el fragment**. Fes clic fora o prem **Esc** per tancar el desplegable.

Quan els fragments queden molt junts, el gestor reserva primer l'espai dels cercles i després amplia els que tenen lloc per al codi. Evita els altres indicadors, les dinàmiques, el text de pentagrama, les expressions i les síl·labes visibles. En una vista molt comprimida pot faltar espai fins i tot per al cercle. Amplia el zoom o utilitza **Llista** per accedir al fragment. La posició del cercle no modifica l'interval de síntesi.

## Comparar i conservar preses

1. Atura la reproducció i obre la càpsula del fragment. Tria el número d'una presa i, si té capes, una lletra. Per exemple, **1B** és la segona capa de la primera presa.
2. Prem **Compara**. La selecció queda com a **Referència**. Tria un altre número o una altra capa per canviar la **Prova**. Pots comparar dues capes de la mateixa presa. Alterna els dos botons per escoltar cada WAV des de l'inici. Tornar a prémer el que sona l'atura.
3. La preescolta deixa intacta la reproducció de la partitura. **Presa** indica què tens a punt de triar. En acabar la cua, prem **✓** per fixar només la mostra o **Fixa i protegeix** per fixar-la i protegir també les altres capes de la presa. Quan es tracta d'un WAV estimat, només es protegeix aquell fitxer.
4. Comprova la marca verda i torna a reproduir la partitura. Després de tancar i reobrir la peça, comprova que es manté la tria. Els números poden canviar quan afegeixes preses. El vincle es desa amb l'identificador del WAV i la data de modificació.

La comparació és temporal. Les preses desactualitzades es poden escoltar, però cal regenerar-les abans de fixar-les. Per recuperar la selecció automàtica, prem el codi del fragment i **Desfés la tria**. Les proteccions es mantenen fins que les retiris expressament. El gestor impedeix eliminar un WAV amb una tria desada encara que el desprotegeixis.

## Síntesi per lots

Activa **Cantai → Genera en lot** per treballar directament sobre la partitura. Cada clic sobre una franja ressaltada o el seu **+** envia una única petició. Si hi ha més d’una veu al mateix pentagrama, mira el color i la posició de les franges. Un fragment en cua no s’envia dues vegades. Prem **Esc** o torna a prémer **Genera en lot** per recuperar els controls habituals. La cua continua treballant. Si tens el desplegable de la cua obert, el primer **Esc** el tanca.

Per revisar les peticions abans d’enviar-les, utilitza **Llista** o **Selecció**.

**Llista** i **Selecció** amaguen per defecte els fragments que ja tenen àudio candidat. Això inclou els trams coberts per més d’una presa compatible de la mateixa veu. Una petició sense WAV, una presa que ja no coincideix amb la lletra o les notes i un tram cobert només en part continuen disponibles si no hi ha cap altra candidata vigent.

Prem **Tots (n)** per consultar els fragments amagats. Queden exclosos de la generació col·lectiva fins i tot si prems **Tria-les totes**. Per demanar una altra presa, obre el fragment concret i prem la fletxa circular. Una candidata estimada pot requerir que en comprovis la vinculació. El recompte de la barra indica les vinculacions actives.

- **Selecció**. A la partitura general, selecciona uns compassos en un o més pentagrames. Prem **Selecció** per revisar les veus que hi tenen notes de Cantai. Activa **Tots els pentagrames** per aplicar els mateixos compassos a la resta del cor. Canviar l’abast torna a marcar totes les veus disponibles. Desmarca les que vulguis excloure.
- **Llista**. Marca les caselles de diversos fragments, encara que no siguin consecutius. Fes clic al text d’una fila per obrir el detall individual.
- **A la cua (n)**. Revisa el recompte i prem el botó. Cada veu del tram seleccionat genera una petició independent. Si el tram talla una lligadura, amplia la selecció. Les repeticions ambigües també es descarten. Les peticions que ja són a la cua queden excloses.

A la partitura, el **violeta** indica una petició pendent i el número n’indica la posició. El **verd blavós** identifica la presa activa amb el percentatge de síntesi o un triangle si hi ha poc espai. En acabar o retirar una petició, el marcador torna a indicar l’estat del vincle.

## Cua de síntesi durant la reproducció

En mode **Manual**, prem el cercle d’un fragment i la fletxa circular. Repeteix els dos clics amb dos fragments més. Pots continuar escoltant la partitura. **Cua · 2** indica dues peticions pendents, a banda de la que s'està processant. La barra mostra la veu i els compassos en curs. Desplega la cua per veure l’ordre de les peticions.

- La fletxa **↑** (Fes-la primera) situa una petició just després de l'activa. Les altres mantenen l'ordre relatiu.
- **Salta aquesta** deixa d'esperar la petició activa i passa a la següent. Si el motor ja ha rebut una petició, encara la pot acabar. El botó només apareix si hi ha alguna petició pendent.
- La **×** d'una fila retira només aquella petició. **Atura tot** buida la cua desplegada. Quan només queda la petició activa, el quadrat d’aturada permet cancel·lar-la. Un clic fora del desplegable el tanca i la cua continua.

Si un fragment amb la indicació Ooh no avança en 15 segons, pots reintentar-lo amb **Sense Ooh**. Després de tres minuts sense cap augment del percentatge, el gestor registra la incidència i continua amb la següent petició. Revisa les preses abans de repetir-la. Seleccionar compassos, editar o desfer un canvi manté l’ordre de la cua. Cada petició conserva les notes i la lletra del moment de l’enviament. Si després les canvies, la presa antiga pot quedar marcada com a desactualitzada. En desfer el canvi es torna a comprovar si coincideix. Pots retirar una petició pendent amb la **×** o saltar la que s’està processant.

Tancar la partitura buida la cua d’aquell document. Si una pista desapareix o canvia de so, es descarta la petició que ja no té la destinació original i es continua amb la següent.

Per provar-ho, demana A, B i C durant la reproducció. Mentre A està activa, avança C i comprova que l'ordre sigui A, C, B. Repeteix la prova saltant A. En acabar, torna a iniciar la reproducció per comprovar les preses vinculades.

## Conservació d’àudios

**Àudios** revisa les preses manuals registrades per a la partitura oberta. El filtre de síntesi només serveix per evitar repetir peticions. Un cercle buit no demostra que un WAV sigui prescindible. El format de l’inventari i les limitacions es descriuen a [cantai/audio-ownership.md](https://github.com/aaronFortuno/MuseScore/blob/cantai/cantai/audio-ownership.md). La purga global queda pendent.

## Descàrregues de Windows

Cada actualització de la branca `studio-personal` del fork demana una compilació de Windows x64 a [GitHub Actions](https://github.com/aaronFortuno/MuseScore/actions/workflows/cantai-windows.yml?query=branch%3Astudio-personal). Amb la sessió iniciada a GitHub, obre l'última execució verda i descarrega el ZIP des del resum. Els paquets de proves es conserven fins a 30 dies. Si una compilació nova falla, continua disponible l'anterior mentre no hagi caducat.

Abans de publicar el ZIP, el flux l'extreu en una carpeta temporal i exporta la prova de dues veus a MusicXML amb el programa del paquet. També desa la prova de barres en format MSCZ i comprova els estils per pentagrama i compàs. Comprova els vuit compassos i les síl·labes del compàs 5. Per repetir aquesta comprovació localment, executa `python cantai/verify_bundle.py build-cantai`. Aquesta prova no requereix llicència de Cantai ni avalua el resultat sonor.

## Compilació des del codi

La base és MuseScore `e32154cc04`, amb el submòdul muse `c9eeeaba0a`. Els canvis del motor es guarden a `cantai/muse.patch` i s'apliquen abans de compilar. El submòdul muse_deps conserva la referència oficial. La primera compilació local va utilitzar la memòria cau disponible amb el prebuilt.lock de fe37c95 i optimitzacions desactivades. Les compilacions noves fan servir les dependències oficials i Release.

Per a Windows x64, prepara Git, Python 3.10 o posterior, Visual Studio 2022 amb C++ i l'SDK de Windows, Qt MSVC x64 (localment 6.10.2 amb Qt5Compat, NetworkAuth, ShaderTools i WebSockets), CMake i Ninja. Fes servir un camí curt. Des de la consola x64 de Visual Studio, amb accés a Internet per a les dependències, executa:

```bat
git clone --branch studio-personal --single-branch --recurse-submodules https://github.com/aaronFortuno/MuseScore.git MuseScore-Cantai
cd MuseScore-Cantai
set "QTDIR=C:\Qt\6.10.2\msvc2022_64"
cantai\Compila-Cantai.cmd
```

El ZIP es crea a `build-cantai`. La compilació és incremental. Per actualitzar una còpia de proves sense edicions pròpies, executa aquestes ordres una a una i atura't si alguna falla:

```bat
python cantai\framework.py unapply
git pull --ff-only
git submodule update --init --recursive
cantai\Compila-Cantai.cmd
```

## Desenvolupament

- `python cantai/framework.py check` verifica els sis fitxers del motor reproduïts localment.
- `python cantai/framework.py save` actualitza el pedaç a partir dels fitxers de Cantai del submòdul. Revisa el diff abans de fer commit. Afegeix explícitament al codi de l'script els fitxers nous si s'amplia l'abast.
- Per a la còpia local ja compilada, executa `python cm-source/cantai/package.py studio-install` des de la carpeta de treball. Utilitza una instal·lació dedicada sense dades personals.
- Conserva aquesta branca separada de les contribucions a MuseScore. No pugis memòries cau, perfils, partitures de treball o compilacions al codi font.

## Seguiment

La versió 0.13 reutilitza els components de MuseScore per als botons, les icones, les llistes i la navegació. Per revisar-la, prova els temes clar i fosc i redueix l'amplada de la vista. Comprova que els menús no tapin els seus propis controls i que una selecció es mantingui mentre obres el fragment. Verifica també que en una partitura sense Cantai no aparegui la barra.

La versió 0.15 fa servir el context de traducció `cantai` de Qt. El text original és en anglès. Per afegir un idioma, tradueix un catàleg `share/locale/cantai_<idioma>.ts` amb Qt Linguist, conserva els marcadors `%1`, `%2` i `%3`, i torna a configurar CMake. El procés de compilació instal·la els `.qm` a `locale`. Els estats de cerca i d’error són independents del text mostrat.

Queda pendent la prova amb lector de pantalla i validar amb el motor real la cua durant la reproducció, el reintent sense Ooh i el resultat sonor de les capes.

Codi sota GPLv3. Consulta [LICENSE.txt](../LICENSE.txt).
