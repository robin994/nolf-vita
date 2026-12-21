"""Common DAT placement order for the client mesh and server pickup."""
import re
import rez

def definitions(index):
    attrs=rez.read(index['ATTRIBUTES/INTELITEMS.TXT']).decode('latin1')
    result={}
    for section in re.split(r'\[Intel\d+\]',attrs)[1:]:
        prop=dict(re.findall(r'(?m)^\s*(Name|Filename|Skin)\s*=\s*"([^"]+)"',section))
        default=re.search(r'(?m)^\s*DefaultTextId\s*=\s*(\d+)',section)
        if 'Name' in prop:
            prop['default']=int(default[1]) if default else 0
            result[prop['Name']]=prop
    return result

def slots(level,placed):
    items=[o for o in placed if o['class']=='Intelligence']
    if len(items)>32:raise ValueError(level)
    result={}
    for j,o in enumerate(items):
        # The training scene reserves 14..24 for destructible props.
        slot=int(o['Name'][12:]) if level=='T01S03' else j
        if slot in result.values() or slot>=32:raise ValueError(level)
        result[id(o)]=slot
    return result
