import type { secureBrowser } from "./secure-browser.ts";
// Use a standardized method identifier with no payment URL. The negative updated
// total fails validation before a transaction can be completed.
const start = `const host=window.parent as Window & typeof globalThis;const total={label:'Total',amount:{currency:'USD',value:'2.00'}};const request=new host.PaymentRequest([{supportedMethods:'basic-card'}],{total},{requestShipping:true});const invalid={...total,amount:{currency:'USD',value:'-1.00'}};let reads=0;`;
const end = `const pending=request.show(Promise.resolve(update));try{await pending;throw Error('Expected invalid total rejection');}catch(e){if(!(e instanceof host.TypeError))throw e;print(reads,e.name);}`;

export function paymentUpdates({ run, group }: ReturnType<typeof secureBrowser>) {
  run(
    "PaymentRequest.show",
    start +
      `const update={total:invalid};` +
      end +
      `try{await request.show(Promise.resolve(update));}catch(e){print((e as Error).name);}`
  );
  group(
    "PaymentDetailsUpdate",
    start,
    {
      error: `const update:PaymentDetailsUpdate={total:invalid,get error(){reads++;return 'invalid';}};`,
      paymentMethodErrors: `const update:PaymentDetailsUpdate={total:invalid,get paymentMethodErrors(){reads++;return {label:'invalid'};}};`,
      shippingAddressErrors: `const update:PaymentDetailsUpdate={total:invalid,get shippingAddressErrors(){reads++;return {city:'invalid'};}};`,
      total: `const update:PaymentDetailsUpdate={get total(){reads++;return invalid;}};`
    },
    end
  );
  const fields = [
    "addressLine",
    "city",
    "country",
    "dependentLocality",
    "organization",
    "phone",
    "postalCode",
    "recipient",
    "region",
    "sortingCode"
  ];
  for (const key of fields) {
    run(
      "AddressErrors." + key,
      start +
        `const errors:AddressErrors={get ${key}(){reads++;return 'invalid';}};const update:PaymentDetailsUpdate={total:invalid,shippingAddressErrors:errors};` +
        end
    );
  }
}
