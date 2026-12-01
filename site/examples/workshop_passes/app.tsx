import type {Scoped} from "std/callable";
import {ReadPasses, Release, Reserve} from "./inventory.ts";
import type {Passes, Receipt} from "./inventory.ts";

type ShowRows = () => void;
type Submit = (quantity: s32) => Receipt;

interface TableProps {
    children: Scoped<ShowRows>;
}

interface ActionProps {
    name: string;
    quantity: s32;
    submit: Submit;
}

interface TotalsProps {
    passes: Passes;
}

function Activity(props: TableProps): void {
    nativePrint("<table><caption>Reservation activity</caption>\n");
    nativePrint("<thead><tr><th scope=\"col\">Action</th><th scope=\"col\">Passes</th>");
    nativePrint("<th scope=\"col\">Result</th><th scope=\"col\">Available</th>");
    nativePrint("<th scope=\"col\">Reserved</th></tr></thead>\n<tbody>\n");
    props.children();
    nativePrint("</tbody></table>\n");
}

function Action(props: ActionProps): void {
    const receipt: Receipt = props.submit(props.quantity);
    const result: string = receipt.accepted ? "Accepted" : "Rejected";
    nativePrint("<tr><th scope=\"row\">%</th><td>%</td><td>%</td><td>%</td><td>%</td></tr>\n",
        props.name, props.quantity, result, receipt.passes.available, receipt.passes.reserved);
}

function Totals(props: TotalsProps): void {
    nativePrint("<p role=\"status\">% available, % reserved</p>\n", props.passes.available, props.passes.reserved);
}

export function main(): void {
    nativePrint("<section aria-labelledby=\"workshop-title\">\n");
    nativePrint("<h1 id=\"workshop-title\">Workshop passes</h1>\n");
    <Totals passes={ReadPasses()}/>;
    <Activity>
        <Action name="Reserve" quantity={3n} submit={Reserve}/>
        <Action name="Reserve" quantity={6n} submit={Reserve}/>
        <Action name="Release" quantity={2n} submit={Release}/>
        <Action name="Release" quantity={5n} submit={Release}/>
        <Action name="Reserve" quantity={7n} submit={Reserve}/>
    </Activity>;
    <Totals passes={ReadPasses()}/>;
    nativePrint("</section>\n");
}
