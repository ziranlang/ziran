// Sloppy functions share their parameters with their arguments object.
function run(name, source) {
  try {
    console.log(name, (0, eval)(source));
  } catch (error) {
    console.log(name, error.name);
  }
}
run("callee", "(function f(){return arguments.callee===f})()");
run(
  "map",
  "(function(a,b){arguments[0]=5;b=6;return [a,b,arguments[0],arguments[1],arguments.length].join()})(1,2)"
);
run(
  "few",
  "(function(a,b){b=6;arguments[1]=9;return [a,b,arguments[1],arguments.length].join()})(1)"
);
run(
  "del",
  "(function(a){delete arguments[0];arguments[0]=2;return a+','+arguments[0]})(1)"
);
run(
  "def",
  "(function(a){Object.defineProperty(arguments,'0',{writable:false});a=2;return arguments[0]+JSON.stringify(Object.getOwnPropertyDescriptor(arguments,'0'))})(1)"
);
run(
  "get",
  "(function(a){Object.defineProperty(arguments,'0',{get(){return 7}});a=2;return arguments[0]})(1)"
);
run(
  "keys",
  "(function(a,b){return Object.getOwnPropertyNames(arguments).join()+Object.prototype.toString.call(arguments)+Object.keys(arguments)})(1,2)"
);
run(
  "strict",
  "(function(a){'use strict';a=2;try{arguments.callee}catch(e){return e.name+arguments[0]}})(1)"
);
run(
  "spread",
  "(function(a,b){a=8;return Math.max(...arguments)+[...arguments].join()})(1,2)"
);
run(
  "slice",
  "(function(a,b){a=8;return Array.prototype.slice.call(arguments).join()})(1,2)"
);
run("fact", "(function(n){return n<2?1:n*arguments.callee(n-1)})(5)");
run(
  "closure",
  "(function(a){var g=()=>arguments[0];a=3;return g()+(()=>{arguments[0]=4;return a})()})(1)"
);
run(
  "gen",
  "(function*(a){a=3;yield arguments[0];arguments[0]=9;yield a})(1).next().value"
);
run("over", "(function(a){var arguments=[7];return arguments[0]+a})(1)");
run("default", "(function(a=1){arguments[0]=5;return a})(2)");
run("evals", "(function(a){eval('arguments[0]=5');return a})(2)");
run(
  "write",
  "(function(a){arguments.callee='x';arguments.length=0;return arguments.callee+arguments.length+a})(2)"
);
run("json", "(function(a,b){a=9;return JSON.stringify(arguments)})(1,2)");
run(
  "freeze",
  "(function(a){Object.freeze(arguments);a=2;return arguments[0]+','+Object.isFrozen(arguments)})(1)"
);
run("$", "(function($,_){arguments[0]=5;_=1;return $+arguments[1]})(1,3)");
run(
  "caller",
  "function c(){return c.caller} String(c())+Object.getOwnPropertyNames(c).sort()+JSON.stringify(Object.getOwnPropertyDescriptor(c,'caller'))"
);
run(
  "strictcaller",
  "(function(){'use strict';function g(){return g.caller} return g()})()"
);
run("arrowcaller", "(()=>1).caller");
run("methodcaller", "({m(){}}).m.hasOwnProperty('caller')");
run("genc", "(function*(){}).hasOwnProperty('caller')");
run("repeated", "(function(a,a){return a+arguments[0]+arguments.length})(1,2)");
run("repeated", "(function(a,b,a){arguments[2]=9;arguments[0]=5;return a})(1,2,3)");
run("repeated", "(function(a,a){'use strict';return a})(1,2)");
run("repeated", "'use strict';(function(a,a){return a})(1,2)");
run("repeated", "((a,a)=>a)(1,2)");
run("repeated", "({m(a,a){return a}}).m(1,2)");
run("repeated", "(function(a,a=1){return a})(1,2)");
run("repeated", "(function(a,...a){return a})(1,2)");
run("repeated", "Function('a','a','return a')(1,2)");
run("repeated", "Function('a,a','b','return a+b')(1,2,3)");
run("repeated", "Function('a','a','\"use strict\";return a')(1,2)");
run("repeated", "class A{m(a,a){}}");
run("repeated", "(function(a,a){var a;return a})(1,2)");
const made = (make) => {
  try {
    const value = make();
    console.log(typeof value, value.length, value(5, 6, 7));
  } catch (error) {
    console.log((error && error.name) || error);
  }
};
var x;
var n = null;
var o = {
  toString() {
    return "return 1;";
  }
};
var p = {
  toString: function () {
    return "a";
  }
};
var body = Object("return a");
var one = new Object(1);
var ab = "a,b",
  bad = {
    toString() {
      throw 7;
    }
  },
  bad2 = {
    toString() {
      throw 8;
    }
  };
made(() => new Function(x));
made(() => new Function(n));
made(() => Function(o));
made(() => Function(p, body));
made(() => Function(one));
made(() => Function(p + "," + "b", body));
made(() => Function(bad, bad2));
made(() => Function(p, x));
made(() => Function(n, body));
made(() => Function(ab, body));
made(() => Function({}));
made(() => Function(p, bad));
