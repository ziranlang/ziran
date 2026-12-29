"""Compile a real PDF import to ZX and exercise the public reader and service."""
import json
import os
from pathlib import Path
import subprocess
import tempfile
import argparse

from run import ROOT, document
from operators import stream

CLIENT = '''import { print } from "ziran";
import { readPage, readObject } from "ziran/pdf/pdf";
import source from "./fixture.pdf";
const matched = readPage(source, 0, 120, { language: "es-PY", name: "Ana" });
const unmatched = readPage(source, 0, 120, { language: "es-PY", name: "Ben" });
const page = readPage(source, 0, 120);
const next = readPage(source, 1, 120);
print(JSON.stringify([source.mime, page, next, readPage(source, 2, 120), matched.text, unmatched.text,
  readObject(source, 0, "FileTrailer"), readObject(source, 1, "Catalog"),
  readObject(source, 2, "PageTreeNodeRoot"), readObject(source, 8, "AnnotText"),
  readObject(source, 8, "Catalog"), readObject(source, 4, "Stream"),
  readObject(source, 1, "Unknown"), readObject(source, -1, "Catalog"),
  readObject(source, 1, "Catalog", 1), readObject(source, 1.5, "Catalog")]));
'''


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--web', action='store_true')
    args = parser.parse_args()
    compiler = ROOT / 'build/ziran-compile'
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), MAKEFLAGS='-j1')
    with tempfile.TemporaryDirectory() as directory:
        tmp = Path(directory)
        notes = [b'<< /Type /Annot /Subtype /Text /Rect [10 10 30 30] /Contents <FEFF00430061006600E9> '
                 b'/Lang (es) /StructParent 7 /ca 0.75 /BM /Multiply /Popup 11 0 R /Open true '
                 b'/Name /Key /RC (<body>Draft</body>) /NM (review) /T (Ana) /Subj (Draft) /F 4 /CA 0.5 /C [0.5] /Border [0 0 2] >>',
                 b'<< /Type /Annot /Subtype /Square /AF [12 0 R] /IRT 8 0 R /Rect [50 10 60 20] /RD [1 2 3 1] /IC [0 1 0] /BS << /W 3 /S /D /D [4 2] >> /BE << /S /C /I 1.5 >> /C [0 1 1 0] >>']
        notes.append(b'<< /Type /OCG /Name (Editor) /Usage << /Language << /Lang (es-PY) >> '
                     b'/User << /Type /Ind /Name (Ana) >> >> >>')
        notes.append(b'<< /Type /Annot /Subtype /Popup /Parent 8 0 R /Rect [50 40 90 70] >>')
        notes.append(b'<< /Type /Filespec /F (Cafe.txt) /UF <FEFF00430061006600E9002E007400780074> '
                     b'/Desc (Notes) /CI << /Rank << /D 2.5 /P (no.) >> >> /AFRelationship /Data /EF << /F 13 0 R /UF 13 0 R >> >>')
        notes.append(stream('/Type /EmbeddedFile /Subtype /text#2Fplain /Params << /Size 5 '
                            '/ModDate (D:20240102030405Z) >>', 'hello'))
        notes.append(stream('/Type /XObject /Subtype /Form /BBox [0 0 4 4] /AF [12 0 R]', '0 0 4 4 re f'))
        notes.extend([b'<< /Type /StructTreeRoot /K 16 0 R /AF [12 0 R] /ParentTree << /Nums [3 [16 0 R] 7 17 0 R] >> >>',
                      b'<< /Type /StructElem /S /Span /Pg 4 0 R /P 15 0 R /K [0 17 0 R] /AF [12 0 R] >>',
                      b'<< /Type /StructElem /S /Annot /Pg 4 0 R /P 16 0 R /K << /Type /OBJR /Obj 8 0 R >> >>'])
        notes.extend([b'<< /Type /Annot /Subtype /Link /Rect [0 0 20 10] /QuadPoints [1 1 19 1 19 9 1 9] /Dest [3 0 R /XYZ null 42 1.5] >>',
                      b'<< /Type /Annot /Subtype /Link /Rect [40 0 60 10] /H /O /A << /S /URI /URI (guide) /IsMap true /Next [<< /S /Named /N /NextPage >> << /S /GoToR /F (part.pdf) /D <410042> /NewWindow false >> << /S /GoToE /T << /R /P /T << /R /C /P <410042> /A (cover) >> >> /D [7 /Fit] >>] >> >>'])
        notes.append(b'<< /Type /Annot /Subtype /Ink /Rect [0 0 40 40] /InkList [[2 3 4 5] [6 7 8 9 10 11]] >>')
        notes.extend([b'<< /Type /Annot /Subtype /Widget /Rect [0 10 25 20] /Parent 22 0 R /H /O /MK << /R -90 /BC [1 0 0] /BG [0.5] >> >>',
                      b'<< /T (city) /FT /Ch /Ff 2097152 /V [(A) (C)] /DV (B) /Kids [21 0 R] '
                      b'/Opt [[(A) (Asuncion)] (B) [(C) (Cordoba)]] /I [0 2] /TI 1 /TU (City) /TM (place) >>'])
        notes.append(b'<< /Type /Annot /Subtype /Line /Rect [0 0 50 50] /L [5 6 30 31] /LE [/Circle /ClosedArrow] '
                     b'/LL -5 /LLE 2 /LLO 1.5 /Cap true /Contents (Width) /CP /Top /CO [-2 3] >>')
        notes.append(stream('/Type /XObject /Subtype /Form /BBox [0 0 8 4]', '0 0 8 4 re f'))
        notes.append(b'<< /Type /Annot /Subtype /Widget /FT /Btn /T (go) /Ff 65536 /Rect [0 10 25 20] '
                     b'/A << /S /Named /N /NextPage >> /AA << /Fo << /S /GoTo /D [4 0 R /Fit] >> >> /MK << /R -90 /TP 1 /I 24 0 R /IF << /FB true /A [0 1] >> >> >>')
        from test_widgets import BUTTON_FONT, BUTTON_DESCRIPTOR
        notes.extend([b'<< /Type /Annot /Subtype /Widget /FT /Btn /T (split) /Ff 65536 /Rect [0 0 40 20] '
                      b'/DA (/Button 10 Tf 0 g) /MK << /TP 4 /CA (AB) /I 24 0 R >> >>',
                      BUTTON_FONT.replace(b'16 0 R', b'28 0 R'), BUTTON_DESCRIPTOR])
        notes.append(b'<< /Type /Annot /Subtype /Screen /Rect [0 0 20 10] /A << /S /Named /N /FirstPage >> '
                     b'/AA << /PV << /S /GoTo /D [3 0 R /Fit] >> >> >>')
        notes.extend([b'<< /Type /Outlines /First 31 0 R /Last 31 0 R /Count 1 >>',
                      b'<< /Title (Contents) /Parent 30 0 R /First 32 0 R /Last 32 0 R /Count -1 /F 3 /C [0 0.5 1] /SE 16 0 R >>',
                      b'<< /Title (Next) /Parent 31 0 R /Dest [3 0 R /Fit] >>'])
        notes.extend([b'<< /Type /Thread /F 34 0 R /I << /Title (Feature) /Author (Ana) >> >>',
                      b'<< /Type /Bead /T 33 0 R /P 4 0 R /R [1 2 11 12] /N 35 0 R /V 35 0 R >>',
                      b'<< /P 3 0 R /R [4 5 20 30] /N 34 0 R /V 34 0 R >>'])
        notes.append(b'<< /Author (Ana) /CreationDate (D:20240229) /AAPL:Keywords [(one) (two)] /Trapped /False >>')
        notes.append(b'<< /Type /Folder /ID 0 /Name (Root) /CI << /Rank 7 >> >>')
        from test_pages import gray_profile
        gray = gray_profile()
        notes.append(stream('/N 1', gray.decode('latin1')))
        catalog = ('/Requirements [<< /S /Navigation /V << /ADBE << /BaseVersion /1.7 /ExtensionLevel 3 >> >> /Penalty 42 /RH << /S /JS /Script (check) >> >>] '
                   '/OutputIntents [<< /S /GTS_PDFA1 /OutputConditionIdentifier (Archive) /DestOutputProfileRef << /ProfileName (Proof) /ProfileCS (RGB ) /ICCVersion <04400000> /CheckSum <00ff112233445566778899aabbccddee> /ColorantTable [/Red /Green /Blue] /URLs [<< /FS /URL /F (https://www.color.org/profiles/) >>] >> >>] /Collection << /Folders 37 0 R /Split << /Direction /V /Position 35 >> /Colors << /CardBorder [1 .5 0] >> '
                   '/View /T /D (<0>review) /Schema << /Rank << /Subtype /N /N (Rank) /E true >> >> '
                   '/Sort << /S /Rank /A false >> >> /Lang (es-PY) /PageMode /FullScreen /PageLayout /TwoPageRight /OpenAction [3 0 R /XYZ null 36 1] '
                   '/ViewerPreferences << /PrintScaling /None /Enforce [/PrintScaling] /NumCopies 3 /PrintPageRange [2 2] /Duplex /DuplexFlipShortEdge /PickTrayByPDFSize true /Direction /R2L /NonFullScreenPageMode /UseOutlines /ViewArea /ArtBox '
                   '/HideToolbar true /FitWindow true /DisplayDocTitle true >> /Threads [33 0 R] /Outlines 30 0 R /AcroForm << /Fields [22 0 R 25 0 R 26 0 R] /Q 2 /DA (/F1 10 Tf 0 g) /DR << /Font << /F1 7 0 R /Button 27 0 R >> >> >> /Version /2.0 /URI << /Base (https://pdfa.org/) >> /StructTreeRoot 15 0 R /PageLabels << /Nums [0 << /S /r /St 4 >> 1 << /P (A-) /S /D >>] >> /Names << /EmbeddedFiles << /Names [(<0>review) 12 0 R] >> >> /OCProperties << /OCGs [10 0 R] /D << /OFF [10 0 R] /AS ['
                   '<< /Event /View /OCGs [10 0 R] /Category [/Language /User] >>] >> >>')
        marks = '/Stamp Do /Stamp Do BT /F1 16 Tf 8 40 Td /Span << /MCID 0 /ActualText (First) >> BDC (1st) Tj EMC /OC /Editor BDC /Span << /ActualText (Edit) >> BDC (E) Tj EMC EMC ET'
        (tmp / 'fixture.pdf').write_bytes(document(marks, resources='/XObject << /Stamp 14 0 R >> /Properties << /Editor 10 0 R >>',
                                                 attributes='/OutputIntents [<< /S /GTS_PDFX /OutputConditionIdentifier (Press) /DestOutputProfile 38 0 R >>] /BoxColorInfo << /ArtBox << /C [0 .5 1] /S /D /D [5 2] >> >> /VP [<< /BBox [5 6 25 16] /Measure << /R (1:2) /X [<< /U (cm) /C .5 >>] /D [<< /U (cm) /C 1 >>] /A [<< /U (cm2) /C 1 >>] >> >> << /BBox [10 5 110 65] /Measure << /Subtype /GEO /GCS << /Type /GEOGCS /EPSG 4326 >> /GPTS [10 20 12 20 12 21 10 21] /LPTS [0 0 0 1 1 1 1 0] >> >>] /LastModified (D:20250102123456Z) /Dur 3.5 /Trans << /S /Fly /M /O /Di /None /SS .5 /B true /D .25 >> /B [34 0 R] /UserUnit 1.5 /Rotate -90 /ArtBox [4 5 72 60] /StructParents 3 /Annots [8 0 R 9 0 R 11 0 R 18 0 R 19 0 R 20 0 R 21 0 R 23 0 R 25 0 R 26 0 R 29 0 R] /AA << /O << /S /Named /N /NextPage >> >>', extra=notes, catalog=catalog).replace(b'trailer\n<<', b'trailer\n<< /Info 36 0 R'))
        entry, image = tmp / 'main.ts', tmp / 'main.zx'
        entry.write_text(CLIENT)
        subprocess.run([compiler, 'source', entry, '-o', image], cwd=ROOT, env=env, check=True)
        output = subprocess.check_output([compiler, 'run', image], cwd=ROOT, env=env, text=True)
        if args.web:
            web, worker = tmp / 'viewer', tmp / 'worker.mjs'
            subprocess.run([compiler, 'build', image, '--target', 'web', '-o', web], cwd=ROOT, env=env, check=True)
            assert image.read_bytes() == (tmp / 'viewer-web.zx').read_bytes()
            setup = ("import {freezeWorker} from './tests/coverage/freeze.ts';"
                     "freezeWorker(process.cwd(), process.cwd() + '/tests/coverage/pdf/web.ts', process.argv[2]);")
            subprocess.run(['node', '--input-type=module', '-e', setup, ROOT / 'tests/coverage/freeze.ts', worker], cwd=ROOT, env=env, check=True)
            actual = subprocess.check_output(['node', worker, image, tmp / 'viewer-native-module.mjs'],
                                             cwd=ROOT, env=env, text=True)
            native_result, web_result = json.loads(output), json.loads(actual)
            for result in (native_result, web_result):
                assert result[1] and result[2], (result is web_result, str(result)[:350])
                assert result[1]['image']['__ziranImage'] != result[2]['image']['__ziranImage']
                for page in result[1:3]:
                    assert page['image']['mime'] == ('image/x-ziran-rgba' if result is web_result else 'image/png')
                    del page['image']
            assert native_result == web_result, 'Web and native results differ'
            print('Identical ZX image and matching native and WebAssembly PDF reader results')
        mime, first, second, invalid, matched, unmatched, *objects = json.loads(output)
        assert (matched, unmatched) == ('FirstEdit', 'First'), (matched, unmatched)
        trailer, catalog, tree, annotation, wrong = [{f['key']: f for f in fields} for fields in objects[:5]]
        assert trailer['Root']['objectNumber'] == 1 and catalog['Pages']['objectNumber'] == 2
        assert tree['Count']['value'] == '2' and tree['MediaBox']['value'] == '0 0 120 80'
        assert annotation['Contents']['value'] == 'Café' and annotation['F']['value'] == '4'
        assert wrong['Pages']['status'] == 'missing' and wrong['Type']['status'] == 'choice'
        assert objects[5:] == [None] * 5, objects[5:]
        assert mime == 'application/pdf' and invalid is None, output
        for page, width, height, text in [(first, 120, 180, 'First'), (second, 40, 60, 'Two')]:
            assert page['count'] == 2 and page['width'] == width and page['height'] == height, output
            assert page['text'] == text and page['image']['mime'] == 'image/png', output
        assert first['image']['__ziranImage'] != second['image']['__ziranImage'], output
        assert first['userUnit'] == 1.5 and first['rotation'] == 270
        assert first['mediaBox'] == first['cropBox'] == first['bleedBox'] == first['trimBox'] == [0, 0, 120, 80]
        for page in (first, second):
            assert page['requirementsComplete'] and page['requirements'] == [dict(
                kind='Navigation', penalty=42, version=None, extensions=[dict(prefix='ADBE', base='1.7', level=3)],
                handlers=[dict(kind='JS', script='check')], filter=None, targetNumber=0, targetGeneration=0)]
        assert first['outputIntentsComplete'] and second['outputIntentsComplete']
        assert first['pageOutputIntents'] and not second['pageOutputIntents']
        assert first['outputIntents'] == [dict(subtype='GTS_PDFX', identifier='Press', condition=None, registry=None,
            info=None, profileReference=None, profile=dict(objectNumber=38, generation=0, components=1, colorSpace='GRAY', deviceClass='mntr',
            version='2.1.0', alternate='DeviceGray', range=[0, 1], encodedLength=len(gray), decodedLength=len(gray), declaredLength=None))]
        assert second['outputIntents'] == [dict(subtype='GTS_PDFA1', identifier='Archive', condition=None, registry=None,
                                            info=None, profile=None, profileReference=dict(name='Proof', colorSpace='RGB ', versionHex='04400000',
                                            checksumHex='00ff112233445566778899aabbccddee', colorants=['Red', 'Green', 'Blue'],
                                            urls=['https://www.color.org/profiles/']))]
        assert first['viewportsComplete'] and second['viewportsComplete'] and second['viewports'] == []
        unit = dict(unit='cm', factor=.5, fraction='D', denominator=16, fixed=False,
                    thousands=',', decimal='.', prefix=' ', suffix=' ', unitFirst=False)
        assert first['viewports'] == [dict(name=None, box=[5, 6, 25, 16], geospatial=None, measure=dict(
            ratio='1:2', origin=[5, 6], width=10, height=5, yToX=None, x=[unit], y=[unit],
            distance=[dict(unit, factor=1)], area=[dict(unit, unit='cm2', factor=1)], angle=[], slope=[])),
            dict(name=None, box=[10, 5, 110, 65], measure=None, geospatial=dict(
                source=dict(type='GEOGCS', epsg=4326, wkt=None), display=None, units=[], bounds=[], matrix=[],
                pagePoints=[10, 5, 10, 65, 110, 65, 110, 5], groundPoints=[10, 20, 12, 20, 12, 21, 10, 21]))]
        assert first['artBox'] == [4, 5, 72, 60] and second['artBox'] == [0, 0, 40, 60]
        assert first['widgetsComplete'] and second['widgetsComplete'] and second['widgets'] == []
        assert first['widgets'][:1] == [dict(annotation=6, highlight='O',
                                         appearance=dict(rotation=270, borderColor='#ff0000', backgroundColor='#808080',
                                                         caption='', rolloverCaption='', downCaption='', textPosition=0,
                                                         scaleWhen='A', scaleType='P', iconAlignment=[0.5, 0.5],
                                                         fitBounds=False, icons=[], captionSize=None),
                                         name='city', kind='listBox', alternate='City',
                                         mapping='place', flags=2097152, values=['A', 'C'], defaults=['B'],
                                         appearanceState='', defaultAppearance='/F1 10 Tf 0 g', alignment=2,
                                         maxLength=-1, indices=[0, 2], topIndex=1, exports=['A', 'B', 'C'],
                                         labels=['Asuncion', 'B', 'Cordoba'])], first['widgets']
        assert first['pageActionsComplete'] and second['pageActionsComplete'] and not second['pageActions']
        assert [(a['annotation'], a['trigger'], a['action'], a['page']) for a in first['pageActions']] == [
            (-1, 'O', 'Named', 1), (10, 'A', 'Named', 0), (10, 'PV', 'GoTo', 1)]
        assert first['widgetActionsComplete'] and second['widgetActionsComplete'] and not second['widgetActions']
        assert [(a['annotation'], a['trigger'], a['action'], a['page']) for a in first['widgetActions']] == [
            (8, 'A', 'Named', 1), (8, 'Fo', 'GoTo', 0)]
        split = first['widgets'][2]['appearance']
        assert split['captionSize'] == [13.34, 9.25] and split['icons'][0]['fittedRect'] is None
        button = first['widgets'][1]['appearance']
        assert button['fitBounds'] and button['iconAlignment'] == [0, 1]
        assert button['icons'] == [dict(state='normal', objectNumber=24, generation=0,
                                        decodedLength=12, bounds=[0, 0, 8, 4], fittedRect=[20, 10, 25, 20])], button
        assert first['annotationsComplete'] and second['annotationsComplete'], output
        assert second['annotations'] == [], output
        assert first['labelComplete'] and second['labelComplete']
        assert [first['label'], second['label']] == ['iv', 'A-1']
        assert first['filesComplete'] and second['filesComplete']
        entry = dict(source='nameTree', annotation=-1, key='<0>review', objectNumber=12, generation=0,
                     filename='Cafe.txt', unicodeName='Café.txt', description='Notes', relationship='Data',
                     fileSystem='', streamNumber=13, streamGeneration=0, mime='text/plain', size=5,
                     encodedLength=5, decodedLength=-1, volatile=False, created='', modified='D:20240102030405Z',
                     checksum='', xobjectNumber=0, xobjectGeneration=0, structureNumber=0, structureGeneration=0)
        root_file = dict(entry, source='structureRoot', structureNumber=15, key='')
        assert first['files'] == [entry, root_file, dict(entry, source='structureElement', structureNumber=16, key=''),
                                  dict(entry, source='annotation', annotation=1, key=''),
                                  dict(entry, source='xobject', xobjectNumber=14, key='')], first['files']
        assert second['files'] == [entry, root_file], second['files']
        for page, order in [(first, 0), (second, -1)]:
            assert page['articlesComplete']
            assert page['articles'] == [dict(objectNumber=33, generation=0, title='Feature', author='Ana',
                metadataNumber=0, metadataGeneration=0, beads=[
                    dict(objectNumber=34, generation=0, page=0, pageOrder=order, rect=[1, 2, 11, 12]),
                    dict(objectNumber=35, generation=0, page=1, pageOrder=-1, rect=[4, 5, 20, 30])])]
        for current, side, other in [(first, 'right', 1), (second, 'left', 0)]:
            assert current['collection'] == dict(view='T', initialFile=0, complete=True, splitDirection='V',
                splitPosition=35, rowFolders=[0], colors=dict(background=None, cardBackground=None,
                cardBorder='#ff8000', primaryText=None, secondaryText=None), folders=[dict(id=0, parent=-1,
                name='Root', description=None, created=None, modified=None, cells=[dict(value=7, prefix=None)])],
                fields=[dict(key='Rank', label='Rank', subtype='N', visible=True, editable=True, sortRank=0, ascending=False)],
                rows=[[dict(value=2.5, prefix='no.')]])
            assert current['metadata'] == dict(title=None, author='Ana', subject=None, keywords=None,
                creator=None, producer=None, pdfxVersion=None, language='es-PY', created='2024-02-29T00:00:00',
                modified=None, pageModified='2025-01-02T12:34:56Z' if current is first else None,
                trapped='False', appleKeywords=['one', 'two'], complete=True)
            assert current['presentation'] == dict(layout='TwoPageRight', mode='FullScreen', windowMode='UseOutlines',
                printScaling='None', enforcePrintScaling=True, duplex='DuplexFlipShortEdge', pickTrayByPDFSize=True,
                numCopies=3, printPageRange=[2, 2], printSelected=current is second,
                boxGuides=[dict(box='ArtBox', rect=[4, 5, 72, 60], color='#0080ff', width=1, dashes=[5, 2])] if current is first else [],
                advanceAfter=3.5 if current is first else None,
                transition=dict(style='Fly', duration=.25, vertical=False, outward=True, direction=None,
                                scale=.5, opaque=True) if current is first else None,
                side=side, facingPage=other, rightToLeft=True, hideToolbar=True, hideMenubar=False, hideWindowUI=False,
                fitWindow=True, centerWindow=False, displayDocTitle=True, windowTitle=None, complete=True,
                viewArea=current['artBox'], viewClip=current['cropBox'], printArea=current['cropBox'], printClip=current['cropBox'])
            opening, = current['openActions']
            assert current['openActionsComplete'] and opening['page'] == 1 and opening['args'] == [None, 36, 1]
            assert opening['annotation'] == -1 and opening['parent'] == -1 and 'trigger' not in opening
        assert first['outlinesComplete'] and second['outlinesComplete'] and first['outlines'] == second['outlines']
        root, child = first['outlines']
        assert root == dict(title='Contents', parent=-1, visible=True, expanded=False, color='#0080ff',
                            italic=True, bold=True, structureNumber=16, structureGeneration=0, actions=[])
        assert child['parent'] == 0 and not child['visible'] and child['title'] == 'Next'
        action, = child['actions']
        assert action['page'] == 1 and action['fit'] == 'Fit' and action['annotation'] == -1
        assert 'trigger' not in action and 'highlight' not in action
        assert first['linksComplete'] and second['linksComplete'] and second['links'] == []
        target = dict(annotation=4, page=-1, fit='', args=[], uri='', base='', isMap=False, highlight='O',
                      parent=-1, command='', filename='', keyType='', keyHex='', newWindow=None, targetPath=[])
        assert first['links'] == [dict(target, annotation=3, action='Dest', page=1, fit='XYZ', args=[None, 42, 1.5], highlight='I'),
                                  dict(target, action='URI', uri='guide', base='https://pdfa.org/', isMap=True),
                                  dict(target, action='Named', parent=1, command='NextPage', page=1),
                                  dict(target, action='GoToR', parent=1, filename='part.pdf', keyType='string',
                                       keyHex='410042', newWindow=False),
                                  dict(target, action='GoToE', parent=1, page=7, fit='Fit', targetPath=[
                                      dict(relation='P', nameHex=None, page=-1, pageKeyHex=None, annotation=-1, annotationName=None),
                                      dict(relation='C', nameHex=None, page=-1, pageKeyHex='410042', annotation=-1, annotationName='cover')])], first['links']
        note, square, popup = first['annotations'][:3]
        assert note == dict(subtype='Text', rect=[10, 10, 30, 30], name='review', contents='Café',
                            flags=4, author='Ana', subject='Draft', opacity=0.5, color='#808080',
                            borderWidth=2, borderDetails=dict(style='S', horizontalRadius=0, verticalRadius=0,
                                                             dashes=[], effect='S', intensity=0),
                            created='', modified='', language='es', structureParent=7,
                            fillOpacity=0.75, blendMode='Multiply', popup=2, popupParent=-1, open=True,
                            richContents='<body>Draft</body>', inReplyTo=-1, replyType='', icon='Key',
                            state='', stateModel='', intent='', quadPoints=[], line=[], vertices=[],
                            callout=[], insets=[], inkList=[], interiorColor='', startEnding='', endEnding='',
                            leaderLength=0, leaderExtension=0, leaderOffset=0, showCaption=False,
                            captionPosition='', captionOffset=[]), output
        line = first['annotations'][7]
        assert (line['startEnding'], line['endEnding']) == ('Circle', 'ClosedArrow')
        assert (line['leaderLength'], line['leaderExtension'], line['leaderOffset']) == (-5, 2, 1.5)
        assert line['showCaption'] and line['captionPosition'] == 'Top' and line['captionOffset'] == [-2, 3]
        assert square['borderDetails'] == dict(style='D', horizontalRadius=0, verticalRadius=0,
                                               dashes=[4, 2], effect='C', intensity=1.5)
        assert popup['borderDetails'] is None
        assert square['insets'] == [1, 2, 3, 1] and square['interiorColor'] == '#00ff00'
        assert first['annotations'][3]['quadPoints'] == [1, 1, 19, 1, 19, 9, 1, 9]
        assert first['annotations'][5]['inkList'] == [[2, 3, 4, 5], [6, 7, 8, 9, 10, 11]]
        assert popup['popupParent'] == 0 and popup['popup'] == -1 and not popup['open'], popup
        assert square['inReplyTo'] == 0 and square['replyType'] == 'R', square
        assert square['subtype'] == 'Square' and square['borderWidth'] == 3 and square['color'] == '#ff0000', output
        print('ZX PDF import, typed objects, page dimensions, text, annotations, image replacement and out-of-range rejection passed')


if __name__ == '__main__':
    main()
