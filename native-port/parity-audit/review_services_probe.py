import argparse,contextlib,hashlib,json,pathlib,runpy,subprocess,tempfile,xmlrpc.client
p=argparse.ArgumentParser();p.add_argument('--native',type=pathlib.Path,required=True);p.add_argument('--work',type=pathlib.Path,required=True);p.add_argument('--tests',type=pathlib.Path,required=True);a=p.parse_args()
a.work.mkdir(parents=True,exist_ok=True)
mod=runpy.run_path(str(a.tests/'preview_entry_network.py'))
server_type,viewer_type,post=mod['PreviewServer'],mod['Viewer'],mod['post']
caps=['GetObjectPhysicsData','GetObjectCost','ResourceCostSelected','HomeLocation','GroupMemberData','LandResources','AttachmentResources','NewFileAgentInventory','CopyInventoryFromNotecard','GetDisplayNames','CreateInventoryCategory','DispatchRegionInfo','EventQueueGet']
with tempfile.TemporaryDirectory(dir=a.work,prefix='service-caps-') as tmp:
 root=pathlib.Path(tmp);cfg=root/'region.ini';native=a.native.resolve()
 cfg.write_text('[NativeServer]\nListenAddress=127.0.0.1\nEnableLocalRegion=true\nEnableRegionAssets=false\nUserAccountDatabase=users.db\nAuthenticationDatabase=users.db\nInventoryDatabase=inventory.db\nGridUserDatabase=gridusers.db\n[Network]\nhttp_listener_port=0\n[NativeRegion]\nID=aaaaaaaa-1111-4111-8111-111111111111\nName=Service Audit\nUDPPort=0\nBindAddress=127.0.0.1\nExternalHost=127.0.0.1\n[GridService]\nDefaultRegionFlags=+DefaultRegion +FallbackRegion\n[LoginService]\nRequireInventory=true\n[ClientStack.LindenCaps]\nCap_HomeLocation=localhost\nCap_GroupMemberData=localhost\nCap_LandResources=localhost\nCap_AttachmentResources=localhost\n')
 command=[str(native),'--config',str(cfg)]
 for flags,password in [(['--init-db'],None),(['--create-user','Audit','Services'],'audit-only-password\n')]:
  result=subprocess.run(command+flags,cwd=root,input=password,text=True,capture_output=True,timeout=40)
  assert result.returncode==0,result.stdout+result.stderr
 server=server_type(command,root,a.work/'server.log');viewer=None
 try:
  url=server.start()
  with xmlrpc.client.ServerProxy(url) as rpc:
   login=rpc.login_to_simulator(dict(first='Audit',last='Services',passwd='audit-only-password',start='home',channel='Audit',version='1'))
  assert login.get('login')=='true',login
  viewer=viewer_type(login);viewer.connect()
  offered=post(login['seed_capability'],caps)
  result={'binarySha256':hashlib.sha256(native.read_bytes()).hexdigest(),'requested':caps,'offered':list(offered),'notOffered':[c for c in caps if c not in offered],
  'scope':'Explicit localhost switches set for HomeLocation, GroupMemberData, LandResources, AttachmentResources; defaults for BunchOfCaps handlers. Seed activation uses actual UDP arrival.'}
  assert 'CreateInventoryCategory' in offered and 'EventQueueGet' in offered,offered
  (a.work/'results.json').write_text(json.dumps(result,indent=2)+'\n')
  print(json.dumps(result,indent=2))
 finally:
  if viewer:viewer.socket.close()
  server.stop()
