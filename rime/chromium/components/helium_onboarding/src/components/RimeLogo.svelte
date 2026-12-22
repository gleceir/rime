<!-- You can use, redistribute, and/or modify this source code under
     the terms of the GPL-3.0 license that can be found in the LICENSE file. -->

<!-- Rime's soft crystal mark, from resources/branding, in place of Helium's
     logo. It takes the same props as HeliumLogo from @imput/helium-prism. It
     is drawn in frost, as on the new tab page: logo-frost.svg's ice gradient
     on a dark page and its deeper version on a light one. -->
<script lang="ts">
    import type { ClassValue } from "svelte/elements";

    type Props = {
        height?: string;
        class?: ClassValue;
    };

    let { height = "28px", class: className }: Props = $props();

    // Each logo on the page needs its own gradient id.
    const uid = $props.id();
    const gradientId = `rime-frost-${uid}`;
</script>

<span class={["rime-logo", className]} style:height aria-hidden="true">
    <svg xmlns="http://www.w3.org/2000/svg" viewBox="162 162 700 700">
        <defs>
            <linearGradient id={gradientId} x1="0" y1="0" x2="0" y2="1">
                <stop offset="0" class="frost-top" />
                <stop offset="1" class="frost-bottom" />
            </linearGradient>
        </defs>
        <path
            fill="url(#{gradientId})"
            stroke="url(#{gradientId})"
            stroke-width="64"
            stroke-linejoin="round"
            d="M574.0 276.0L512.0 198.0L450.0 276.0L450.0 748.0L512.0 826.0L574.0 748.0ZM338.6 340.3L240.1 355.0L276.6 447.7L685.4 683.7L783.9 669.0L747.4 576.3ZM276.6 576.3L240.1 669.0L338.6 683.7L747.4 447.7L783.9 355.0L685.4 340.3Z"
        />
    </svg>
</span>

<style>
    .rime-logo {
        display: inline-flex;
        flex: 0 0 auto;
        width: auto;
    }

    .rime-logo svg {
        display: block;
        width: auto;
        height: 100%;
    }

    /* The deeper frost, for a light page. */
    .frost-top {
        stop-color: #8ccbe0;
    }

    .frost-bottom {
        stop-color: #2a84a4;
    }

    @media (prefers-color-scheme: dark) {
        .frost-top {
            stop-color: #eaf7fc;
        }

        .frost-bottom {
            stop-color: #8ec9dd;
        }
    }
</style>
