import type { Case } from "./cases.ts";

export const contextListeners: Case[] = [];
const ctx = "java.beans.beancontext.BeanContext",
  member = ctx + "MembershipListener",
  event = ctx + "MembershipEvent",
  svc = ctx + "Services",
  watch = svc + "Listener",
  available = ctx + "ServiceAvailableEvent",
  revoked = ctx + "ServiceRevokedEvent",
  provider = ctx + "ServiceProvider",
  cls = "java.lang.Class",
  obj = "java.lang.Object";

function check(
  owner: string,
  sig: string,
  declarations: string,
  setup: string,
  expression: string
) {
  const api = owner + "." + sig;
  contextListeners.push({
    api,
    id: "context-listener-" + api,
    section: "",
    declarations,
    setup,
    expression
  });
}

const membership = `import ${member};
import ${event};
class Membership implements BeanContextMembershipListener {
 int count=0;
 public void childrenAdded(BeanContextMembershipEvent e){count+=e.size();}
 public void childrenRemoved(BeanContextMembershipEvent e){count-=e.size();}
}`;
for (const owner of [ctx, ctx + "Support"]) {
  const init = `${owner} c=new ${ctx}Support();var w=new Membership();c.addBeanContextMembershipListener(w);`;
  check(
    owner,
    `addBeanContextMembershipListener(${member})`,
    membership,
    init + 'c.add("one");c.add("two");c.remove("one");',
    "w.count"
  );
  check(
    owner,
    `removeBeanContextMembershipListener(${member})`,
    membership,
    init + 'c.add("one");c.removeBeanContextMembershipListener(w);c.add("two");',
    "w.count"
  );
}
for (const method of ["childrenAdded", "childrenRemoved"]) {
  check(
    member,
    `${method}(${event})`,
    membership,
    `var w=new Membership();${member} l=w;l.${method}(new ${event}(new ${ctx}Support(),new Object[]{"a","b"}));`,
    "w.count"
  );
}
const services = `import ${watch};
import ${available};
import ${revoked};
class Observer implements BeanContextServicesListener {
 int count=0;
 public void serviceAvailable(BeanContextServiceAvailableEvent e){count++;}
 public void serviceRevoked(BeanContextServiceRevokedEvent e){if(e.isCurrentServiceInvalidNow())count--;}
}`;
const init = `var c=new ${svc}Support();var w=new Observer();c.addBeanContextServicesListener(w);var src=new ${svc}Support();`,
  add = `c.serviceAvailable(new ${available}(src,String.class));`,
  remove = `c.serviceRevoked(new ${revoked}(src,String.class,true));`;
check(
  svc + "Support",
  `serviceAvailable(${available})`,
  services,
  init + add,
  "w.count"
);
check(
  svc + "Support",
  `serviceRevoked(${revoked})`,
  services,
  init + add + remove,
  "w.count"
);
check(
  watch,
  `serviceAvailable(${available})`,
  services,
  init + `${watch} l=w;l.serviceAvailable(new ${available}(src,String.class));`,
  "w.count"
);
const offers = `import ${provider};
import ${svc};
import java.util.Iterator;
class Offers implements BeanContextServiceProvider {
 int releases=0;
 public Object getService(BeanContextServices c,Object user,Class type,Object selector){return selector;}
 public void releaseService(BeanContextServices c,Object user,Object service){releases++;}
 public Iterator<String> getCurrentServiceSelectors(BeanContextServices c,Class type){return java.util.List.of("blue").iterator();}
}`;
for (const owner of [svc, svc + "Support"]) {
  const start = `${owner} c=new ${svc}Support();var p=new Offers();c.addService(String.class,p);`;
  check(
    owner,
    `addService(${cls},${provider})`,
    offers,
    start,
    "c.hasService(String.class)"
  );
  check(
    owner,
    `revokeService(${cls},${provider},boolean)`,
    offers,
    start + "c.revokeService(String.class,p,true);",
    "c.hasService(String.class)"
  );
}
const use = `var c=new ${svc}Support();var offers=new Offers();${provider} p=offers;`;
check(
  provider,
  `getService(${svc},${obj},${cls},${obj})`,
  offers,
  use,
  'p.getService(c,c,String.class,"blue")'
);
check(
  provider,
  `releaseService(${svc},${obj},${obj})`,
  offers,
  use + 'p.releaseService(c,c,"blue");',
  "offers.releases"
);
check(
  provider,
  `getCurrentServiceSelectors(${svc},${cls})`,
  offers,
  use,
  "p.getCurrentServiceSelectors(c,String.class).hasNext()"
);
