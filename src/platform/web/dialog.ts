// Controlled HTML dialogs use the browser's top layer and focus isolation.
export function dialogHost() {
  const opened:HTMLDialogElement[]=[];
  const returnFocus=new WeakMap<HTMLDialogElement,HTMLElement>();
  let savedOverflow:string | undefined;
  let scrollPosition:{x:number;y:number} | undefined;
  const style=document.createElement("style");
  style.textContent="dialog::backdrop{background:rgb(0 0 0 / 32%)}";
  document.head.append(style);
  document.addEventListener("keydown",event=>{
    const dialog=opened.at(-1);
    if(event.key!=="Tab" || !dialog) return;
    const controls=Array.from(dialog.querySelectorAll<HTMLElement>("button,input,select,textarea,a[href],[tabindex]"))
      .filter(element=>element.tabIndex>=0 && !element.matches(":disabled") && element.getClientRects().length>0);
    const current=controls.indexOf(document.activeElement as HTMLElement);
    if(!controls.length || current<0 || event.shiftKey && current===0 || !event.shiftKey && current===controls.length-1) {
      event.preventDefault();(event.shiftKey?controls.at(-1):controls[0])?.focus();
    }
  },true);
  return (wanted:HTMLDialogElement[])=>{
    const entering=!opened.length && wanted.length>0;
    if(entering) scrollPosition={x:window.scrollX,y:window.scrollY};
    const leaving=opened.length>0 && !wanted.length;
    for(let i=opened.length-1;i>=0;i--) if(!wanted.includes(opened[i])) {
      const dialog=opened[i];dialog.close();opened.splice(i,1);
      const target=returnFocus.get(dialog);if(target?.isConnected) target.focus({preventScroll:true});
    }
    for(const dialog of wanted) if(!opened.includes(dialog)) {
      if(document.activeElement instanceof HTMLElement) returnFocus.set(dialog,document.activeElement);
      dialog.removeAttribute("open");
      dialog.showModal();opened.push(dialog);
    }
    if(opened.length && savedOverflow===undefined) {
      savedOverflow=document.documentElement.style.overflow;document.documentElement.style.overflow="hidden";
    } else if(!opened.length && savedOverflow!==undefined) {
      document.documentElement.style.overflow=savedOverflow;savedOverflow=undefined;
    }
    for(const dialog of opened) {
      dialog.style.position="fixed";dialog.style.inset="0";dialog.style.margin="auto";
      dialog.style.maxWidth="calc(100vw - 32px)";dialog.style.maxHeight="calc(100dvh - 32px)";
      dialog.style.overflow="auto";dialog.style.boxSizing="border-box";
    }
    if((entering || leaving) && scrollPosition) window.scrollTo(scrollPosition.x,scrollPosition.y);
    if(leaving) scrollPosition=undefined;
    return opened.at(-1);
  };
}
