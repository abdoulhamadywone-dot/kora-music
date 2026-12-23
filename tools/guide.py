# writes "docs/Guide du pack.html" (one file, pictures inside, opens without Internet)
import base64, json, re
C=json.load(open('pack.json',encoding='utf-8'))
W={'potal':'Dynamics','laabal':'EQ','cellal':'EQ','denoise':'Restoration','deesser':'Dynamics','koravox':'Pitch Shift','yowell':'Pitch Shift','kossam':'Pitch Shift','tempo':'Analyzer','mbaawka':'Mastering'}
T={
'potal':"Cliquez CALER pendant que la voix joue, choisissez un préréglage, puis tournez le grand bouton de gauche : 3 à 7 dB à l'aiguille. Allumez MICRO pour donner à la voix le son d'un micro de studio.",
'laabal':"Choisissez un préréglage, puis glissez les points sur la courbe. Alt + clic sur un point pour n'entendre que cette zone.",
'cellal':"Lancez la voix et cliquez sur l'Assistant : il écoute et propose les corrections. Ne le mettez pas sur la même piste que Laabal, un seul égaliseur suffit.",
'denoise':"Laissez jouer un passage, cliquez ANALYSER, puis gardez seulement ce qui est utile. Mode « Direct, sans retard » pour travailler.",
'deesser':"Montez « Sifflantes » jusqu'à ce que les S soient doux, « Douceur » si les aigus sont durs. ÉCOUTE fait entendre ce qui est enlevé.",
'koravox':"Réglez la tonalité (ou « Détecter la tonalité »), puis choisissez la page AUTOTUNE, HARMONIE ou MIXAGE.",
'yowell':"Studio vocal tout-en-un avec autotune. Utilisez-le à la place de KoraVox sur la voix principale, pas en même temps : deux autotunes à la suite abîment la voix.",
'kossam':"Pour transformer la voix : grave, aiguë, robot, talkbox, foule qui chante. À mettre sur une piste à part ou sur un mot précis.",
'tempo':"À poser sur l'instrumental. Laissez jouer 20 secondes, puis copiez le BPM et la tonalité dans votre projet.",
'mbaawka':"Toujours en dernier, sur la sortie générale, quand le mixage est fini."}
CH=[
('Voix chantée','Sur la piste de la voix',[('denoise','seulement si la prise a du bruit'),('koravox','« Correction naturelle »'),('laabal','« Voix claire »'),('potal','« Voix naturelle » ou « Voix pop devant »'),('deesser','Sifflantes 40 à 60 %')]),
('Rap','Sur la piste de la voix',[('denoise','seulement si la prise a du bruit'),('laabal','« Rap devant »'),('potal','« Rap devant » ou « Rap grosse voix »'),('deesser','Sifflantes 50 %')]),
('Afro, mélodique','Sur la piste de la voix',[('yowell','« Afro / Mélodique »'),('laabal','« Voix claire »'),('potal','« Voix afro moderne »')]),
('Chœurs','Sur une copie de la voix, ou sur le groupe chœurs',[('koravox','« Chœur Afro (tierces & sixtes) »'),('laabal','« Chœurs derrière »'),('potal','« Chœurs collés »')]),
('Foule, effets','Sur une piste à part',[('kossam','onglet FOULE ou VOCODEUR'),('laabal','« Ad-libs téléphone » pour un effet téléphone')]),
('Instrumental','Sur la piste de l\'instrumental',[('tempo','trouve le BPM et la tonalité, puis à retirer'),('laabal','« Faire la place à la voix »')]),
('Groupe de toutes les voix','Sur la piste groupe',[('potal','« Colle légère »')]),
('Morceau fini','Sur la sortie générale',[('mbaawka','son Assistant fait le premier réglage')])]
N={e['id']:e for e in C['effects']}
img=lambda i:'data:image/jpeg;base64,'+base64.b64encode(open(f'docs/images/{i}.jpg','rb').read()).decode()
chains=''.join(f'<article><h3>{t}</h3><p class="where">{w}</p><ol>'+''.join(f'<li><b>{N[i]["name"]}</b><span>{x}</span></li>' for i,x in l)+'</ol></article>' for t,w,l in CH)
cards=''.join(f'<section class="fx" id="{e["id"]}"><img src="{img(e["id"])}" alt="{e["name"]}"><div><h3>{e["name"]} <small>{re.search("[0-9.]+$",e["tag"]).group(0)}</small></h3><p class="what">{e["what"]}</p><p>{T[e["id"]]}</p></div></section>' for e in C['effects'])
html=f'''<!doctype html><html lang="fr"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Guide du Pack Diagnostic Music</title><style>
:root{{--bg:#141518;--pl:#222428;--ln:#3a3d43;--ink:#f1f3f6;--soft:#b9bfc9;--blue:#8cc0ff;--gold:#f0c869}}
*{{box-sizing:border-box}}body{{margin:0;background:var(--bg);color:var(--ink);font:17px/1.6 "Segoe UI",system-ui,sans-serif}}
main{{max-width:1080px;margin:0 auto;padding:40px 24px 80px}}h1{{font-size:40px;line-height:1.15;margin:0 0 6px}}h2{{font-size:26px;margin:56px 0 8px}}h3{{font-size:19px;margin:0}}
.by{{color:var(--blue);margin:0}}.band{{height:14px;margin:26px 0 0;background:repeating-linear-gradient(135deg,transparent 0 8px,var(--gold) 8px 10px),repeating-linear-gradient(45deg,transparent 0 8px,var(--gold) 8px 10px);opacity:.55}}
.lead{{color:var(--soft);max-width:68ch;margin:0 0 18px}}.chains{{display:grid;grid-template-columns:repeat(auto-fill,minmax(300px,1fr));gap:16px}}
article{{background:var(--pl);border:1px solid var(--ln);border-radius:12px;padding:18px 20px}}.where{{color:var(--soft);font-size:15px;margin:2px 0 10px}}ol{{margin:0;padding-left:22px}}li{{margin:7px 0}}li span{{display:block;color:var(--soft);font-size:15px;line-height:1.4}}li::marker{{color:var(--gold);font-weight:700}}
.fx{{display:grid;grid-template-columns:minmax(0,1.1fr) minmax(0,1fr);gap:26px;align-items:center;padding:24px 0;border-top:1px solid var(--ln)}}.fx img{{width:100%;border-radius:10px;display:block}}.fx p{{margin:8px 0 0}}.what{{color:var(--gold)}}small{{color:var(--soft);font-weight:400;font-size:14px}}
table{{border-collapse:collapse;width:100%}}td,th{{text-align:left;vertical-align:top;padding:11px 14px 11px 0;border-top:1px solid var(--ln)}}th{{width:190px}}.steps li{{margin:10px 0}}
@media(max-width:720px){{.fx{{grid-template-columns:1fr}}h1{{font-size:30px}}th{{width:120px}}}}</style></head><body><main>
<h1>Pack Diagnostic Music</h1><p class="by">Version {C["version"]} · 10 effets · Made By Diagnostic Music (Khus)</p><div class="band"></div>
<h2>Dans quel ordre mettre les effets</h2><p class="lead">Posez-les de haut en bas dans les inserts de la piste. Le nom entre guillemets est le préréglage à choisir pour commencer. Ajustez ensuite à l'oreille.</p><div class="chains">{chains}</div>
<h2>Vos effets</h2>{cards}
<h2>Un projet prêt à l'emploi dans Cubase</h2><p class="lead">À faire une seule fois : vos pistes et vos effets seront déjà en place à chaque nouveau morceau.</p>
<ol class="steps"><li>Créez un projet vide, puis les pistes Instrumental, Voix, Doubles, Chœurs, et une piste groupe « Voix ».</li><li>Dirigez la sortie de Voix, Doubles et Chœurs vers le groupe.</li><li>Posez les effets ci-dessus sur chaque piste, avec leurs préréglages.</li><li>Menu Fichier, « Enregistrer comme modèle », et donnez-lui un nom, par exemple « Diagnostic Rap ».</li><li>Au prochain morceau : Fichier, Nouveau projet, choisissez votre modèle.</li></ol>
<h2>Trouver les effets dans votre logiciel</h2><table>
<tr><th>Cubase, Nuendo</th><td>Emplacement d'insert, puis les catégories. Dans Cubase 5 : {", ".join(f"{N[i]['name']} dans {c}" for i,c in W.items())}.</td></tr>
<tr><th>FL Studio</th><td>Options, Manage plugins, Find installed plugins.</td></tr>
<tr><th>Ableton Live</th><td>Options, Preferences, Plug-Ins : activez les dossiers VST3 du système, puis Rescan.</td></tr>
<tr><th>Reaper</th><td>Options, Preferences, Plug-ins, VST : Re-scan.</td></tr>
<tr><th>Studio One</th><td>Ils apparaissent tout seuls au démarrage, sous « Diagnostic Music ».</td></tr>
<tr><th>Pro Tools</th><td>Il ne lit pas le format VST3 : le pack n'y fonctionne pas.</td></tr></table>
<h2>Bon à savoir</h2><ul><li>Les mises à jour se font depuis chaque effet, avec le bouton qui porte son numéro de version. Fermez votre logiciel avant de finir l'installation.</li><li>Tout fonctionne sans Internet, sauf la recherche de mises à jour.</li><li>Si vous aviez corrigé des textes de l'interface en pulaar, une copie est gardée dans <code>C:\\ProgramData\\Diagnostic Music\\Sauvegarde des textes</code>.</li></ul>
</main></body></html>'''
html=html.replace('« ','«\u00a0').replace(' »','\u00a0»').replace(' :','\u00a0:').replace(' %','\u00a0%').replace('src="data\u00a0:','src="data:')
open('docs/Guide du pack.html','w',encoding='utf-8').write(html); print(len(html))
