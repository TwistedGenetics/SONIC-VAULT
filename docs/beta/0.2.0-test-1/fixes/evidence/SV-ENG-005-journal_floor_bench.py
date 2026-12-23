import sqlite3,json,time
c=sqlite3.connect(':memory:'); print('sqlite',sqlite3.sqlite_version)
c.execute("create table command_journal(id integer primary key,command text,payload_json text)")
n=0; tot=0
while tot<64*1024*1024:
    rows=[{"table":"collection_items","rowid":n+i,"before":{"id":n+i,"node_id":3,"item_kind":"original","sample_id":n+i,"virtual_id":None,"sort_key":"a%06d"%(n+i),"display_name":None,"added_at":"2026-12-22T22:00:00Z"},"after":None} for i in range(2000)]
    p=json.dumps({"format":"sonic-vault/organisation-change","version":1,"label":"x","rows":rows},separators=(',',':')); n+=2000; tot+=len(p)
    c.execute("insert into command_journal(command,payload_json) values('organisation.change',?)",(p,))
frm=" FROM command_journal j, json_tree(j.payload_json) t WHERE j.command='organisation.change' AND t.type='integer' AND t.value BETWEEN 1 AND 9007199254740991 AND "
for name,q in [('samples',"SELECT max(t.value)"+frm+"t.key IN ('sample_id','source_sample_id')"),('virtual',"SELECT max(t.value)"+frm+"t.key IN ('virtual_id','virtualId','slice_virtual_id','variation_of_id')"),
 ('rows',"SELECT max(json_extract(r.value,'$.rowid')) FROM command_journal j, json_each(j.payload_json,'$.rows') r WHERE j.command='organisation.change' AND r.type='object' AND json_extract(r.value,'$.table')='virtual_samples' AND json_extract(r.value,'$.rowid') BETWEEN 1 AND 9007199254740991")]:
    t=time.time(); r=c.execute(q).fetchone()[0]; print(name,r,'expected',n-1,round(time.time()-t,2),'s for',tot>>20,'MB',n,'rows')
