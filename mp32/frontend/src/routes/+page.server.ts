import { redirect } from '@sveltejs/kit';
import type { PageServerLoad } from './$types';

export const load: PageServerLoad = ({ cookies }) => {
    const session = cookies.get('session');
    redirect(307, session ? '/home' : '/login');
};